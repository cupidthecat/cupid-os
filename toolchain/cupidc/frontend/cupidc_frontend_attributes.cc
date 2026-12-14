/**
 * @file cupidc_frontend_attributes.cc
 * @brief Read CupidC declaration specifiers and attributes.
 *
 * Parses qualifiers, storage classes, function specifiers,
 * packing and attributes at a declaration.
 */

#include "cupidc_frontend_internal.h"

static ctool_bool cfront_starts_attribute(const cfront_context_t *context) {
    return cfront_peek_is(context, "__attribute__") == CTOOL_TRUE ||
                   cfront_peek_is(context, "__attribute") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool cfront_attributes_any(const cfront_attributes_t *attributes) {
    return attributes->packed == CTOOL_TRUE || attributes->has_alignment == CTOOL_TRUE ||
                   attributes->noreturn == CTOOL_TRUE || attributes->returns_twice == CTOOL_TRUE ||
                   attributes->weak == CTOOL_TRUE || attributes->has_section == CTOOL_TRUE ||
                   attributes->unused == CTOOL_TRUE || attributes->used == CTOOL_TRUE ||
                   attributes->noinline == CTOOL_TRUE || attributes->naked == CTOOL_TRUE ||
                   attributes->target_general_regs_only == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

const ctool_c_pp_token_t *
cfront_first_attribute_token(const cfront_attributes_t *attributes) {
    if (attributes->packed_token != (const ctool_c_pp_token_t *)0) {
        return attributes->packed_token;
    }
    if (attributes->alignment_token != (const ctool_c_pp_token_t *)0) {
        return attributes->alignment_token;
    }
    if (attributes->noreturn_token != (const ctool_c_pp_token_t *)0) {
        return attributes->noreturn_token;
    }
    if (attributes->returns_twice_token != (const ctool_c_pp_token_t *)0) {
        return attributes->returns_twice_token;
    }
    if (attributes->weak_token != (const ctool_c_pp_token_t *)0) {
        return attributes->weak_token;
    }
    if (attributes->unused_token != (const ctool_c_pp_token_t *)0) {
        return attributes->unused_token;
    }
    if (attributes->used_token != (const ctool_c_pp_token_t *)0) {
        return attributes->used_token;
    }
    if (attributes->noinline_token != (const ctool_c_pp_token_t *)0) {
        return attributes->noinline_token;
    }
    if (attributes->naked_token != (const ctool_c_pp_token_t *)0) {
        return attributes->naked_token;
    }
    if (attributes->target_token != (const ctool_c_pp_token_t *)0) {
        return attributes->target_token;
    }
    return attributes->section_token;
}

static ctool_status_t cfront_validate_record_attributes(cfront_context_t *context,
                                                        const cfront_attributes_t *attributes) {
    if (attributes->noreturn == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->noreturn_token,
                                   "noreturn attribute cannot apply to a record type");
    }
    if (attributes->returns_twice == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->returns_twice_token,
                                   "returns_twice attribute cannot apply to a record type");
    }
    if (attributes->weak == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->weak_token,
                                   "weak attribute cannot apply to a record type");
    }
    if (attributes->has_section == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->section_token,
                                   "section attribute cannot apply to a record type");
    }
    if (attributes->unused == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->unused_token,
                                   "unused attribute cannot apply to a record type");
    }
    if (attributes->used == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->used_token,
                                   "used attribute cannot apply to a record type");
    }
    if (attributes->noinline == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->noinline_token,
                                   "noinline attribute cannot apply to a record type");
    }
    if (attributes->naked == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->naked_token,
                                   "naked attribute cannot apply to a record type");
    }
    if (attributes->target_general_regs_only == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   attributes->target_token,
                                   "target attribute cannot apply to a record type");
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_attribute_expected(cfront_context_t *context, const char *spelling,
                                                const char *message) {
    if (cfront_peek_is(context, spelling) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   cfront_peek(context), message);
    }
    (void)cfront_advance(context);
    return CTOOL_OK;
}

ctool_bool ctool_c_section_name_is_valid(ctool_string_t name) {
    static const char relocation_prefix[] = ".rel.";
    ctool_u32 index;
    ctool_bool relocation_name = CTOOL_TRUE;
    if (name.data == (const char *)0 || name.size == 0u ||
        cfront_string_equal(name, ctool_string(".symtab")) == CTOOL_TRUE ||
        cfront_string_equal(name, ctool_string(".strtab")) == CTOOL_TRUE ||
        cfront_string_equal(name, ctool_string(".shstrtab")) == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    if (name.size < (ctool_u32)sizeof(relocation_prefix) - 1u) {
        relocation_name = CTOOL_FALSE;
    } else {
        for (index = 0u; index < (ctool_u32)sizeof(relocation_prefix) - 1u; index++) {
            if (name.data[index] != relocation_prefix[index]) {
                relocation_name = CTOOL_FALSE;
                break;
            }
        }
    }
    if (relocation_name == CTOOL_TRUE) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < name.size; index++) {
        if (name.data[index] == '\0') {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_status_t cfront_parse_section_attribute(cfront_context_t *context,
                                                     cfront_attributes_t *attributes,
                                                     const ctool_c_pp_token_t *name) {
    const ctool_c_pp_token_t *argument;
    ctool_bytes_t decoded = {0};
    ctool_string_t section_name;
    ctool_u32 cursor;
    ctool_status_t status;
    (void)cfront_advance(context);
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, name,
                                   "section attribute requires one string-literal argument");
    }
    (void)cfront_advance(context);
    argument = cfront_peek(context);
    if (cfront_ordinary_narrow_string_token(argument) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, argument,
                                   "section attribute requires an ordinary narrow string literal");
    }
    cursor = context->position;
    while (cursor < context->tape->token_count &&
           context->tape->tokens[cursor].kind == CTOOL_C_PP_TOKEN_STRING) {
        if (cfront_ordinary_narrow_string_token(&context->tape->tokens[cursor]) == CTOOL_FALSE) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                &context->tape->tokens[cursor],
                "section attribute requires ordinary narrow string literals");
        }
        cursor++;
    }
    status = cfront_decode_body_string(context, &decoded);
    if (status != CTOOL_OK) {
        return status;
    }
    if (decoded.size == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   argument, "decoded section name is unavailable");
    }
    section_name.data = (const char *)decoded.data;
    section_name.size = decoded.size - 1u;
    if (ctool_c_section_name_is_valid(section_name) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, argument,
                                   "section attribute names an empty or reserved ELF section");
    }
    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   cfront_peek(context),
                                   "section attribute accepts exactly one string-literal argument");
    }
    (void)cfront_advance(context);
    if (attributes->has_section == CTOOL_TRUE &&
        cfront_string_equal(attributes->section_name, section_name) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, argument,
                                   "one declaration cannot name two different ELF sections");
    }
    attributes->has_section = CTOOL_TRUE;
    attributes->section_name = section_name;
    if (attributes->section_token == (const ctool_c_pp_token_t *)0) {
        attributes->section_token = name;
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_parse_target_attribute(cfront_context_t *context,
                                                    cfront_attributes_t *attributes,
                                                    const ctool_c_pp_token_t *name) {
    const ctool_c_pp_token_t *argument;
    ctool_bytes_t decoded = {0};
    ctool_string_t option;
    ctool_u32 cursor;
    ctool_status_t status;
    (void)cfront_advance(context);
    if (cfront_peek_is(context, "(") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, name,
                                   "target attribute requires one string-literal argument");
    }
    (void)cfront_advance(context);
    argument = cfront_peek(context);
    if (cfront_ordinary_narrow_string_token(argument) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, argument,
                                   "target attribute requires an ordinary narrow string literal");
    }
    cursor = context->position;
    while (cursor < context->tape->token_count &&
           context->tape->tokens[cursor].kind == CTOOL_C_PP_TOKEN_STRING) {
        if (cfront_ordinary_narrow_string_token(&context->tape->tokens[cursor]) == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       &context->tape->tokens[cursor],
                                       "target attribute requires ordinary narrow string literals");
        }
        cursor++;
    }
    status = cfront_decode_body_string(context, &decoded);
    if (status != CTOOL_OK) {
        return status;
    }
    if (decoded.size == 0u) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   argument, "decoded target option is unavailable");
    }
    option.data = (const char *)decoded.data;
    option.size = decoded.size - 1u;
    if (cfront_string_equal(option, ctool_string("general-regs-only")) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   argument, "target attribute option is not supported");
    }
    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                   cfront_peek(context),
                                   "target attribute accepts exactly one string-literal argument");
    }
    (void)cfront_advance(context);
    attributes->target_general_regs_only = CTOOL_TRUE;
    if (attributes->target_token == (const ctool_c_pp_token_t *)0) {
        attributes->target_token = name;
    }
    return CTOOL_OK;
}

ctool_status_t cfront_parse_attributes(cfront_context_t *context,
                                              cfront_attributes_t *attributes) {
    while (cfront_starts_attribute(context) == CTOOL_TRUE) {
        const ctool_c_pp_token_t *attribute = cfront_advance(context);
        ctool_status_t status;
        if (context->request->gnu_extensions == CTOOL_FALSE) {
            return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                       attribute, "GNU attributes require GNU extensions");
        }
        status = cfront_attribute_expected(context, "(",
                                           "GNU attribute requires two opening parentheses");
        if (status == CTOOL_OK) {
            status = cfront_attribute_expected(context, "(",
                                               "GNU attribute requires two opening parentheses");
        }
        if (status != CTOOL_OK) {
            return status;
        }
        while (cfront_peek_is(context, ")") == CTOOL_FALSE) {
            const ctool_c_pp_token_t *name = cfront_peek(context);
            if (name == (const ctool_c_pp_token_t *)0) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                                           attribute, "GNU attribute list is not terminated");
            }
            if (cfront_peek_is(context, ",") == CTOOL_TRUE) {
                (void)cfront_advance(context);
                continue;
            }
            if (cfront_token_is(name, "packed") == CTOOL_TRUE ||
                cfront_token_is(name, "__packed__") == CTOOL_TRUE) {
                attributes->packed = CTOOL_TRUE;
                if (attributes->packed_token == (const ctool_c_pp_token_t *)0) {
                    attributes->packed_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "packed attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "aligned") == CTOOL_TRUE ||
                       cfront_token_is(name, "__aligned__") == CTOOL_TRUE) {
                cfront_integer_t alignment = {CFRONT_GNU_DEFAULT_ALIGNMENT,
                                              CFRONT_INTEGER_SIGNED_32};
                const ctool_c_pp_token_t *argument = name;
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    argument = cfront_peek(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        status = cfront_parse_constant_conditional(context, &alignment);
                        if (status != CTOOL_OK) {
                            return status;
                        }
                    }
                    status = cfront_attribute_expected(
                        context, ")", "aligned attribute argument is not terminated");
                    if (status != CTOOL_OK) {
                        return status;
                    }
                }
                if (cfront_integer_negative(&alignment) == CTOOL_TRUE || alignment.bits == 0ull ||
                    alignment.bits > CFRONT_U32_MAX ||
                    (alignment.bits & (alignment.bits - 1ull)) != 0ull) {
                    return cfront_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE, argument,
                        "aligned attribute requires a positive power-of-two value");
                }
                if (attributes->has_alignment == CTOOL_FALSE ||
                    alignment.bits > (ctool_u64)attributes->alignment) {
                    attributes->alignment = (ctool_u32)alignment.bits;
                    attributes->alignment_token = name;
                }
                attributes->has_alignment = CTOOL_TRUE;
            } else if (cfront_token_is(name, "noreturn") == CTOOL_TRUE ||
                       cfront_token_is(name, "__noreturn__") == CTOOL_TRUE) {
                attributes->noreturn = CTOOL_TRUE;
                if (attributes->noreturn_token == (const ctool_c_pp_token_t *)0) {
                    attributes->noreturn_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "noreturn attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "returns_twice") == CTOOL_TRUE ||
                       cfront_token_is(name, "__returns_twice__") == CTOOL_TRUE) {
                attributes->returns_twice = CTOOL_TRUE;
                if (attributes->returns_twice_token == (const ctool_c_pp_token_t *)0) {
                    attributes->returns_twice_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context),
                            "returns_twice attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "weak") == CTOOL_TRUE ||
                       cfront_token_is(name, "__weak__") == CTOOL_TRUE) {
                attributes->weak = CTOOL_TRUE;
                if (attributes->weak_token == (const ctool_c_pp_token_t *)0) {
                    attributes->weak_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "weak attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "section") == CTOOL_TRUE ||
                       cfront_token_is(name, "__section__") == CTOOL_TRUE) {
                status = cfront_parse_section_attribute(context, attributes, name);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (cfront_token_is(name, "unused") == CTOOL_TRUE ||
                       cfront_token_is(name, "__unused__") == CTOOL_TRUE) {
                attributes->unused = CTOOL_TRUE;
                if (attributes->unused_token == (const ctool_c_pp_token_t *)0) {
                    attributes->unused_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "unused attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "used") == CTOOL_TRUE ||
                       cfront_token_is(name, "__used__") == CTOOL_TRUE) {
                attributes->used = CTOOL_TRUE;
                if (attributes->used_token == (const ctool_c_pp_token_t *)0) {
                    attributes->used_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "used attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "noinline") == CTOOL_TRUE ||
                       cfront_token_is(name, "__noinline__") == CTOOL_TRUE) {
                attributes->noinline = CTOOL_TRUE;
                if (attributes->noinline_token == (const ctool_c_pp_token_t *)0) {
                    attributes->noinline_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "noinline attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "naked") == CTOOL_TRUE ||
                       cfront_token_is(name, "__naked__") == CTOOL_TRUE) {
                attributes->naked = CTOOL_TRUE;
                if (attributes->naked_token == (const ctool_c_pp_token_t *)0) {
                    attributes->naked_token = name;
                }
                (void)cfront_advance(context);
                if (cfront_peek_is(context, "(") == CTOOL_TRUE) {
                    (void)cfront_advance(context);
                    if (cfront_peek_is(context, ")") == CTOOL_FALSE) {
                        return cfront_emit_failure(
                            context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_ATTRIBUTE,
                            cfront_peek(context), "naked attribute does not accept arguments");
                    }
                    (void)cfront_advance(context);
                }
            } else if (cfront_token_is(name, "target") == CTOOL_TRUE ||
                       cfront_token_is(name, "__target__") == CTOOL_TRUE) {
                status = cfront_parse_target_attribute(context, attributes, name);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else {
                return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                           CTOOL_C_PARSE_DIAG_ATTRIBUTE, name,
                                           "GNU attribute is not supported");
            }
            if (cfront_peek_is(context, ",") == CTOOL_FALSE) {
                break;
            }
            (void)cfront_advance(context);
        }
        status = cfront_attribute_expected(context, ")",
                                           "GNU attribute requires two closing parentheses");
        if (status == CTOOL_OK) {
            status = cfront_attribute_expected(context, ")",
                                               "GNU attribute requires two closing parentheses");
        }
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cfront_static_assert_expected(cfront_context_t *context, const char *spelling,
                                                    const char *message) {
    if (cfront_peek_is(context, spelling) == CTOOL_FALSE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATIC_ASSERT,
                                   cfront_peek(context), message);
    }
    (void)cfront_advance(context);
    return CTOOL_OK;
}

static ctool_status_t cfront_string_literal_interior(const ctool_c_pp_token_t *token,
                                                     ctool_bytes_t *interior_out) {
    ctool_u32 first_quote = 0u;
    ctool_u32 last_quote;
    if (token == (const ctool_c_pp_token_t *)0 || interior_out == (ctool_bytes_t *)0 ||
        token->kind != CTOOL_C_PP_TOKEN_STRING) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    last_quote = token->spelling.size;
    while (first_quote < token->spelling.size && token->spelling.data[first_quote] != '"') {
        first_quote++;
    }
    while (last_quote > first_quote && token->spelling.data[last_quote - 1u] != '"') {
        last_quote--;
    }
    if (first_quote >= token->spelling.size || last_quote <= first_quote + 1u) {
        return CTOOL_ERR_INTERNAL;
    }
    *interior_out =
        ctool_bytes(token->spelling.data + first_quote + 1u, last_quote - first_quote - 2u);
    return CTOOL_OK;
}

static ctool_status_t cfront_static_assert_false(cfront_context_t *context,
                                                 const ctool_c_pp_token_t *keyword,
                                                 ctool_u32 message_first, ctool_u32 message_end) {
    static const char prefix[] = "static assertion failed: ";
    const ctool_limits_t *limits = ctool_job_limits(context->job);
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark = ctool_arena_mark(arena);
    char *message = (char *)0;
    ctool_u32 message_size = (ctool_u32)sizeof(prefix) - 1u;
    ctool_u32 cursor;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    ctool_status_t rewind_status;
    for (index = message_first; index < message_end; index++) {
        const ctool_c_pp_token_t *token = cfront_token(context, index);
        ctool_bytes_t interior;
        status = cfront_string_literal_interior(token, &interior);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       keyword, "static assertion message token is malformed");
        }
        if (message_size > CFRONT_U32_MAX - interior.size) {
            return cfront_emit_failure(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PARSE_DIAG_OVERFLOW,
                                       keyword, "static assertion diagnostic exceeds 32-bit size");
        }
        message_size += interior.size;
    }
    if (message_size > limits->diagnostic_message_bytes) {
        return cfront_emit_failure(context, CTOOL_ERR_LIMIT, CTOOL_C_PARSE_DIAG_LIMIT, keyword,
                                   "static assertion diagnostic exceeds configured limit");
    }
    status = ctool_arena_alloc(arena, message_size, 1u, (void **)&message);
    if (status == CTOOL_OK) {
        ctool_string_t text;
        cfront_copy(message, prefix, (ctool_u32)sizeof(prefix) - 1u);
        cursor = (ctool_u32)sizeof(prefix) - 1u;
        for (index = message_first; index < message_end; index++) {
            const ctool_c_pp_token_t *token = cfront_token(context, index);
            ctool_bytes_t interior;
            status = cfront_string_literal_interior(token, &interior);
            if (status != CTOOL_OK) {
                break;
            }
            cfront_copy(message + cursor, interior.data, interior.size);
            cursor += interior.size;
        }
        if (status == CTOOL_OK) {
            text.data = message;
            text.size = message_size;
            status = cfront_emit_failure_string(context, CTOOL_ERR_INPUT,
                                                CTOOL_C_PARSE_DIAG_STATIC_ASSERT, keyword, text);
        }
    } else {
        status = cfront_emit_failure(
            context, status,
            status == CTOOL_ERR_OVERFLOW ? CTOOL_C_PARSE_DIAG_OVERFLOW : CTOOL_C_PARSE_DIAG_LIMIT,
            keyword,
            status == CTOOL_ERR_OVERFLOW ? "static assertion diagnostic exceeds 32-bit size"
                                         : "static assertion diagnostic storage limit exceeded");
    }
    rewind_status = ctool_arena_rewind(arena, mark);
    if (rewind_status != CTOOL_OK) {
        return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                   keyword, "static assertion diagnostic scratch rewind failed");
    }
    return status;
}

ctool_status_t cfront_parse_static_assert(cfront_context_t *context) {
    const ctool_c_pp_token_t *keyword = cfront_advance(context);
    cfront_integer_t value = {0ull, CFRONT_INTEGER_SIGNED_32};
    ctool_u32 message_first = 0u;
    ctool_u32 message_end = 0u;
    ctool_status_t status = cfront_enter_syntax(context, keyword);
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_static_assert_expected(context, "(",
                                           "static assertion requires an opening parenthesis");
    if (status == CTOOL_OK) {
        status = cfront_parse_constant_conditional(context, &value);
    }
    if (status == CTOOL_OK) {
        status =
            cfront_static_assert_expected(context, ",", "C11 static assertion requires a message");
    }
    if (status == CTOOL_OK) {
        const ctool_c_pp_token_t *message = cfront_peek(context);
        if (message == (const ctool_c_pp_token_t *)0 || message->kind != CTOOL_C_PP_TOKEN_STRING) {
            status =
                cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_STATIC_ASSERT,
                                    message, "static assertion message must be a string literal");
        } else {
            message_first = context->position;
            do {
                (void)cfront_advance(context);
            } while (cfront_peek(context) != (const ctool_c_pp_token_t *)0 &&
                     cfront_peek(context)->kind == CTOOL_C_PP_TOKEN_STRING);
            message_end = context->position;
        }
    }
    if (status == CTOOL_OK) {
        status = cfront_static_assert_expected(context, ")",
                                               "static assertion requires a closing parenthesis");
    }
    if (status == CTOOL_OK) {
        status = cfront_static_assert_expected(context, ";",
                                               "static assertion declaration requires a semicolon");
    }
    if (status == CTOOL_OK && value.bits == 0ull) {
        status = cfront_static_assert_false(context, keyword, message_first, message_end);
    }
    cfront_leave_syntax(context);
    return status;
}

ctool_bool cfront_starts_declaration_specifier(const cfront_context_t *context,
                                                      const ctool_c_pp_token_t *token) {
    ctool_u32 typedef_type;
    if (cfront_token_is(token, "__attribute__") == CTOOL_TRUE ||
        cfront_token_is(token, "__attribute") == CTOOL_TRUE ||
        cfront_token_is(token, "typedef") == CTOOL_TRUE ||
        cfront_token_is(token, "extern") == CTOOL_TRUE ||
        cfront_token_is(token, "static") == CTOOL_TRUE ||
        cfront_token_is(token, "auto") == CTOOL_TRUE ||
        cfront_token_is(token, "register") == CTOOL_TRUE ||
        cfront_token_is(token, "inline") == CTOOL_TRUE ||
        cfront_token_is(token, "const") == CTOOL_TRUE ||
        cfront_token_is(token, "volatile") == CTOOL_TRUE ||
        cfront_token_is(token, "restrict") == CTOOL_TRUE ||
        cfront_token_is(token, "_Atomic") == CTOOL_TRUE ||
        cfront_token_is(token, "__builtin_va_list") == CTOOL_TRUE ||
        cfront_token_is(token, "void") == CTOOL_TRUE ||
        cfront_token_is(token, "_Bool") == CTOOL_TRUE ||
        cfront_token_is(token, "char") == CTOOL_TRUE ||
        cfront_token_is(token, "short") == CTOOL_TRUE ||
        cfront_token_is(token, "int") == CTOOL_TRUE ||
        cfront_token_is(token, "long") == CTOOL_TRUE ||
        cfront_token_is(token, "float") == CTOOL_TRUE ||
        cfront_token_is(token, "double") == CTOOL_TRUE ||
        cfront_token_is(token, "signed") == CTOOL_TRUE ||
        cfront_token_is(token, "unsigned") == CTOOL_TRUE ||
        cfront_token_is(token, "struct") == CTOOL_TRUE ||
        cfront_token_is(token, "union") == CTOOL_TRUE ||
        cfront_token_is(token, "enum") == CTOOL_TRUE ||
        cfront_cupid_type_specifier(context, token) != CFRONT_CUPID_TYPE_NONE ||
        (context->request->mode == CTOOL_C_PP_MODE_CUPID &&
         cfront_token_is(token, "class") == CTOOL_TRUE)) {
        return CTOOL_TRUE;
    }
    return token != (const ctool_c_pp_token_t *)0 && token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
                   cfront_find_typedef(context, token->spelling, &typedef_type) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t
cfront_record_type_body(cfront_context_t *context, ctool_c_record_kind_t record_kind,
                        ctool_u32 *type_out, ctool_bool *anonymous_definition_out,
                        ctool_bool *definition_out, ctool_bool *tag_previously_visible_out);

static ctool_status_t cfront_record_type(cfront_context_t *context,
                                         ctool_c_record_kind_t record_kind, ctool_u32 *type_out,
                                         ctool_bool *anonymous_definition_out,
                                         ctool_bool *definition_out,
                                         ctool_bool *tag_previously_visible_out) {
    ctool_status_t status = cfront_enter_syntax(context, cfront_peek(context));
    if (status != CTOOL_OK) {
        return status;
    }
    status = cfront_record_type_body(context, record_kind, type_out, anonymous_definition_out,
                                     definition_out, tag_previously_visible_out);
    cfront_leave_syntax(context);
    return status;
}

static ctool_status_t
cfront_record_type_body(cfront_context_t *context, ctool_c_record_kind_t record_kind,
                        ctool_u32 *type_out, ctool_bool *anonymous_definition_out,
                        ctool_bool *definition_out, ctool_bool *tag_previously_visible_out) {
    const ctool_c_pp_token_t *keyword = cfront_advance(context);
    const ctool_c_pp_token_t *name_token;
    ctool_string_t name = ctool_string("");
    ctool_c_tag_t existing_tag;
    ctool_c_type_node_t node;
    ctool_u32 type = CFRONT_NONE;
    ctool_u32 current_tag_mark = 0u;
    ctool_bool has_existing = CTOOL_FALSE;
    cfront_attributes_t record_attributes;
    ctool_status_t status;
    cfront_zero(&record_attributes, (ctool_u32)sizeof(record_attributes));
    cfront_zero(&node, (ctool_u32)sizeof(node));
    *anonymous_definition_out = CTOOL_FALSE;
    *definition_out = CTOOL_FALSE;
    *tag_previously_visible_out = CTOOL_FALSE;
    status = cfront_parse_attributes(context, &record_attributes);
    if (status != CTOOL_OK) {
        return status;
    }
    name_token = cfront_peek(context);
    if (name_token != (const ctool_c_pp_token_t *)0 &&
        name_token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
        cfront_token_is(name_token, "{") == CTOOL_FALSE) {
        if (cfront_reserved_identifier(context, name_token) == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_TYPE_NAME,
                                       name_token, "record tag cannot use a reserved word");
        }
        name = name_token->spelling;
        *tag_previously_visible_out = cfront_find_tag(context, name, (ctool_c_tag_t *)0);
        (void)cfront_advance(context);
        status = cfront_parse_attributes(context, &record_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_current_tag_scope_mark(context, &current_tag_mark);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       name_token, "record tag scope is unavailable");
        }
        has_existing =
            cfront_peek_is(context, "{") == CTOOL_TRUE || cfront_peek_is(context, ";") == CTOOL_TRUE
                ? cfront_find_tag_from(context, current_tag_mark, name, &existing_tag)
                : cfront_find_tag(context, name, &existing_tag);
        if (has_existing == CTOOL_TRUE) {
            status = cfront_type_get(context, existing_tag.type, &node);
            if (status != CTOOL_OK || node.kind != CTOOL_C_TYPE_RECORD ||
                node.record_kind != record_kind) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_REDEFINITION, name_token,
                                           "tag is redeclared with a different kind");
            }
            type = existing_tag.type;
        }
    }
    status = cfront_validate_record_attributes(context, &record_attributes);
    if (status != CTOOL_OK) {
        return status;
    }
    if (cfront_peek_is(context, "{") == CTOOL_FALSE) {
        if (name.size == 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, keyword,
                                       "record specifier requires a tag or definition");
        }
        if (has_existing == CTOOL_FALSE) {
            cfront_node_init(&node, CTOOL_C_TYPE_RECORD, keyword);
            node.record_kind = record_kind;
            node.record_complete = CTOOL_FALSE;
            node.record_packed = record_attributes.packed;
            node.explicit_alignment = record_attributes.alignment;
            status = cfront_type_append(context, &node, &type);
            if (status == CTOOL_OK) {
                status = cfront_append_tag(context, name, type, name_token);
            }
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
        } else if ((record_attributes.packed == CTOOL_TRUE && node.record_packed == CTOOL_FALSE) ||
                   record_attributes.alignment > node.explicit_alignment) {
            if (record_attributes.packed == CTOOL_TRUE) {
                node.record_packed = CTOOL_TRUE;
            }
            if (record_attributes.alignment > node.explicit_alignment) {
                node.explicit_alignment = record_attributes.alignment;
            }
            status = cfront_type_update(context, type, &node);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
        }
        *type_out = type;
        return CTOOL_OK;
    }
    *definition_out = CTOOL_TRUE;
    if (has_existing == CTOOL_TRUE && node.record_complete == CTOOL_TRUE) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_REDEFINITION,
                                   name_token, "record tag already has a definition");
    }
    if (has_existing == CTOOL_FALSE) {
        cfront_node_init(&node, CTOOL_C_TYPE_RECORD, keyword);
        node.record_kind = record_kind;
        node.record_complete = CTOOL_FALSE;
        status = cfront_type_append(context, &node, &type);
        if (status == CTOOL_OK && name.size != 0u) {
            status = cfront_append_tag(context, name, type, name_token);
        }
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    (void)cfront_advance(context);
    {
        ctool_u32 member_head = CFRONT_NONE;
        ctool_u32 member_count = 0u;
        ctool_u32 temporary_mark = cfront_vector_mark(&context->temporary_indices);
        ctool_u32 first_member;
        while (cfront_peek_is(context, "}") == CTOOL_FALSE) {
            if (cfront_peek(context) == (const ctool_c_pp_token_t *)0) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_EXPECTED_TOKEN, cfront_peek(context),
                                           "record definition is missing a closing brace");
            }
            status = cfront_parse_member_declaration(context, &member_head, &member_count);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        (void)cfront_advance(context);
        status = cfront_parse_attributes(context, &record_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_validate_record_attributes(context, &record_attributes);
        if (status != CTOOL_OK) {
            return status;
        }
        first_member = context->members.count;
        while (member_head != CFRONT_NONE) {
            cfront_pending_member_t pending;
            ctool_u32 index = member_head;
            status = cfront_vector_get(&context->pending_members, index, &pending);
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           keyword, "record member chain is invalid");
            }
            status = cfront_vector_append(&context->temporary_indices, &index, (ctool_u32 *)0);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            member_head = pending.previous;
        }
        while (context->temporary_indices.count > temporary_mark) {
            ctool_u32 index;
            cfront_pending_member_t pending;
            status = cfront_vector_get(&context->temporary_indices,
                                       context->temporary_indices.count - 1u, &index);
            if (status == CTOOL_OK) {
                status = cfront_vector_rewind(&context->temporary_indices,
                                              context->temporary_indices.count - 1u);
            }
            if (status == CTOOL_OK) {
                status = cfront_vector_get(&context->pending_members, index, &pending);
            }
            if (status == CTOOL_OK) {
                status = cfront_vector_append(&context->members, &pending.member, (ctool_u32 *)0);
            }
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
        }
        status = cfront_type_get(context, type, &node);
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       keyword, "record placeholder is unavailable");
        }
        node.record_complete = CTOOL_TRUE;
        if (record_attributes.packed == CTOOL_TRUE) {
            node.record_packed = CTOOL_TRUE;
        }
        if (record_attributes.alignment > node.explicit_alignment) {
            node.explicit_alignment = record_attributes.alignment;
        }
        node.first_member = first_member;
        node.member_count = member_count;
        status = cfront_validate_completed_record(context, record_kind, first_member, member_count,
                                                  keyword);
        if (status != CTOOL_OK) {
            return status;
        }
        status = cfront_type_update(context, type, &node);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    *type_out = type;
    *anonymous_definition_out = name.size == 0u ? CTOOL_TRUE : CTOOL_FALSE;
    return CTOOL_OK;
}

ctool_status_t cfront_parse_specifiers(cfront_context_t *context,
                                              cfront_specifiers_t *spec_out) {
    const ctool_c_pp_token_t *first = cfront_peek(context);
    ctool_u32 qualifiers = 0u;
    ctool_u32 typedef_type = CFRONT_NONE;
    ctool_u32 long_count = 0u;
    ctool_bool saw_any = CTOOL_FALSE;
    ctool_bool saw_base = CTOOL_FALSE;
    ctool_bool saw_scalar = CTOOL_FALSE;
    ctool_bool saw_void = CTOOL_FALSE;
    ctool_bool saw_bool = CTOOL_FALSE;
    ctool_bool saw_char = CTOOL_FALSE;
    ctool_bool saw_short = CTOOL_FALSE;
    ctool_bool saw_int = CTOOL_FALSE;
    ctool_bool saw_float = CTOOL_FALSE;
    ctool_bool saw_double = CTOOL_FALSE;
    ctool_bool saw_builtin_va_list = CTOOL_FALSE;
    ctool_bool saw_cupid_type = CTOOL_FALSE;
    ctool_bool saw_signed = CTOOL_FALSE;
    ctool_bool saw_unsigned = CTOOL_FALSE;
    ctool_status_t status;
    cfront_zero(spec_out, (ctool_u32)sizeof(*spec_out));
    spec_out->storage = CFRONT_STORAGE_NONE;
    spec_out->type = CFRONT_NONE;
    if (first != (const ctool_c_pp_token_t *)0) {
        spec_out->location = first->location;
        spec_out->physical_location = first->physical_location;
        spec_out->pack_alignment = first->pack_alignment;
    }
    for (;;) {
        const ctool_c_pp_token_t *token = cfront_peek(context);
        cfront_cupid_type_t cupid_type = cfront_cupid_type_specifier(context, token);
        cfront_storage_t storage = CFRONT_STORAGE_NONE;
        ctool_u32 qualifier = 0u;
        ctool_u32 found_typedef;
        if (cfront_starts_attribute(context) == CTOOL_TRUE) {
            status = cfront_parse_attributes(context, &spec_out->attributes);
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if (cfront_token_is(token, "typedef") == CTOOL_TRUE) {
            storage = CFRONT_STORAGE_TYPEDEF;
        } else if (cfront_token_is(token, "extern") == CTOOL_TRUE) {
            storage = CFRONT_STORAGE_EXTERN;
        } else if (cfront_token_is(token, "static") == CTOOL_TRUE) {
            storage = CFRONT_STORAGE_STATIC;
        } else if (cfront_token_is(token, "auto") == CTOOL_TRUE) {
            storage = CFRONT_STORAGE_AUTO;
        } else if (cfront_token_is(token, "register") == CTOOL_TRUE) {
            storage = CFRONT_STORAGE_REGISTER;
        }
        if (storage != CFRONT_STORAGE_NONE) {
            if (spec_out->storage != CFRONT_STORAGE_NONE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats or conflicts with a storage class");
            }
            spec_out->storage = storage;
            saw_any = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_token_is(token, "inline") == CTOOL_TRUE) {
            spec_out->function_declaration_flags |= CTOOL_C_FUNCTION_DECL_INLINE;
            if (spec_out->inline_token == (const ctool_c_pp_token_t *)0) {
                spec_out->inline_token = token;
            }
            saw_any = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_token_is(token, "const") == CTOOL_TRUE) {
            qualifier = CTOOL_C_QUAL_CONST;
        } else if (cfront_token_is(token, "volatile") == CTOOL_TRUE) {
            qualifier = CTOOL_C_QUAL_VOLATILE;
        } else if (cfront_token_is(token, "restrict") == CTOOL_TRUE) {
            qualifier = CTOOL_C_QUAL_RESTRICT;
        } else if (cfront_token_is(token, "_Atomic") == CTOOL_TRUE) {
            qualifier = CTOOL_C_QUAL_ATOMIC;
        }
        if (qualifier != 0u) {
            qualifiers |= qualifier;
            saw_any = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        }
        if (cupid_type != CFRONT_CUPID_TYPE_NONE) {
            if (saw_base == CTOOL_TRUE || saw_scalar == CTOOL_TRUE || typedef_type != CFRONT_NONE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                    "declaration combines a Cupid type with another base type");
            }
            status = cfront_cupid_type(context, cupid_type, token, &typedef_type);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            saw_any = CTOOL_TRUE;
            saw_base = CTOOL_TRUE;
            saw_cupid_type = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_token_is(token, "__builtin_va_list") == CTOOL_TRUE) {
            if (context->request->gnu_extensions == CTOOL_FALSE) {
                return cfront_emit_failure(context, CTOOL_ERR_UNSUPPORTED,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "variadic builtins require GNU extensions");
            }
            if (saw_base == CTOOL_TRUE || saw_scalar == CTOOL_TRUE || typedef_type != CFRONT_NONE ||
                saw_builtin_va_list == CTOOL_TRUE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                    saw_cupid_type == CTOOL_TRUE
                        ? "declaration combines a Cupid type with another base type"
                        : "declaration has more than one base type");
            }
            status = cfront_builtin_va_list_type(context, token, &typedef_type);
            if (status != CTOOL_OK) {
                return cfront_storage_failure(context, status);
            }
            saw_any = CTOOL_TRUE;
            saw_base = CTOOL_TRUE;
            saw_builtin_va_list = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        }
        if (cfront_token_is(token, "void") == CTOOL_TRUE) {
            if (saw_void == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_void = CTOOL_TRUE;
        } else if (cfront_token_is(token, "_Bool") == CTOOL_TRUE) {
            if (saw_bool == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_bool = CTOOL_TRUE;
        } else if (cfront_token_is(token, "char") == CTOOL_TRUE) {
            if (saw_char == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_char = CTOOL_TRUE;
        } else if (cfront_token_is(token, "short") == CTOOL_TRUE) {
            if (saw_short == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_short = CTOOL_TRUE;
        } else if (cfront_token_is(token, "int") == CTOOL_TRUE) {
            if (saw_int == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_int = CTOOL_TRUE;
        } else if (cfront_token_is(token, "long") == CTOOL_TRUE) {
            long_count++;
            if (long_count > 2u) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration has too many long specifiers");
            }
        } else if (cfront_token_is(token, "float") == CTOOL_TRUE) {
            if (saw_float == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_float = CTOOL_TRUE;
        } else if (cfront_token_is(token, "double") == CTOOL_TRUE) {
            if (saw_double == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_double = CTOOL_TRUE;
        } else if (cfront_token_is(token, "signed") == CTOOL_TRUE) {
            if (saw_signed == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_signed = CTOOL_TRUE;
        } else if (cfront_token_is(token, "unsigned") == CTOOL_TRUE) {
            if (saw_unsigned == CTOOL_TRUE) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                                           "declaration repeats a scalar type specifier");
            }
            saw_unsigned = CTOOL_TRUE;
        } else if (cfront_token_is(token, "struct") == CTOOL_TRUE ||
                   cfront_token_is(token, "union") == CTOOL_TRUE ||
                   (context->request->mode == CTOOL_C_PP_MODE_CUPID &&
                    cfront_token_is(token, "class") == CTOOL_TRUE)) {
            ctool_c_record_kind_t record_kind =
                cfront_token_is(token, "union") == CTOOL_TRUE
                    ? CTOOL_C_RECORD_UNION
                    : (cfront_token_is(token, "class") == CTOOL_TRUE ? CTOOL_C_RECORD_CLASS
                                                                     : CTOOL_C_RECORD_STRUCT);
            if (saw_base == CTOOL_TRUE || saw_scalar == CTOOL_TRUE || typedef_type != CFRONT_NONE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                    saw_cupid_type == CTOOL_TRUE
                        ? "declaration combines a Cupid type with another base type"
                        : "declaration has more than one base type");
            }
            spec_out->block_tag_specifier_token = token;
            status = cfront_record_type(
                context, record_kind, &typedef_type, &spec_out->anonymous_record_definition,
                &spec_out->tag_definition, &spec_out->tag_previously_visible);
            if (status != CTOOL_OK) {
                return status;
            }
            saw_any = CTOOL_TRUE;
            saw_base = CTOOL_TRUE;
            spec_out->empty_declaration_valid =
                spec_out->anonymous_record_definition == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE;
            continue;
        } else if (cfront_token_is(token, "enum") == CTOOL_TRUE) {
            if (saw_base == CTOOL_TRUE || saw_scalar == CTOOL_TRUE || typedef_type != CFRONT_NONE) {
                return cfront_emit_failure(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                    saw_cupid_type == CTOOL_TRUE
                        ? "declaration combines a Cupid type with another base type"
                        : "declaration has more than one base type");
            }
            spec_out->block_tag_specifier_token = token;
            {
                ctool_bool anonymous_enum_definition = CTOOL_FALSE;
                status =
                    cfront_enum_type(context, &typedef_type, &anonymous_enum_definition,
                                     &spec_out->tag_definition, &spec_out->tag_previously_visible);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            saw_any = CTOOL_TRUE;
            saw_base = CTOOL_TRUE;
            spec_out->empty_declaration_valid = CTOOL_TRUE;
            continue;
        } else if (token != (const ctool_c_pp_token_t *)0 &&
                   token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER && saw_base == CTOOL_FALSE &&
                   typedef_type == CFRONT_NONE &&
                   cfront_find_typedef(context, token->spelling, &found_typedef) == CTOOL_TRUE) {
            typedef_type = found_typedef;
            saw_any = CTOOL_TRUE;
            saw_base = CTOOL_TRUE;
            (void)cfront_advance(context);
            continue;
        } else {
            break;
        }
        if (typedef_type != CFRONT_NONE || (saw_base == CTOOL_TRUE && saw_scalar == CTOOL_FALSE)) {
            return cfront_emit_failure(
                context, CTOOL_ERR_INPUT, CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, token,
                saw_cupid_type == CTOOL_TRUE
                    ? "declaration combines a Cupid type with another base type"
                    : "declaration combines a typedef or tag with another base type");
        }
        saw_any = CTOOL_TRUE;
        saw_base = CTOOL_TRUE;
        saw_scalar = CTOOL_TRUE;
        (void)cfront_advance(context);
    }
    if (saw_any == CTOOL_FALSE || (saw_base == CTOOL_FALSE && typedef_type == CFRONT_NONE)) {
        return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                   CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                   "declaration specifiers do not name a type");
    }
    if (typedef_type == CFRONT_NONE) {
        ctool_c_type_kind_t kind = CTOOL_C_TYPE_SIGNED_INT;
        if (saw_signed == CTOOL_TRUE && saw_unsigned == CTOOL_TRUE) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                       "declaration cannot be both signed and unsigned");
        }
        if ((saw_void == CTOOL_TRUE &&
             (saw_bool == CTOOL_TRUE || saw_char == CTOOL_TRUE || saw_short == CTOOL_TRUE ||
              saw_int == CTOOL_TRUE || saw_float == CTOOL_TRUE || saw_double == CTOOL_TRUE ||
              saw_signed == CTOOL_TRUE || saw_unsigned == CTOOL_TRUE || long_count != 0u)) ||
            (saw_bool == CTOOL_TRUE &&
             (saw_char == CTOOL_TRUE || saw_short == CTOOL_TRUE || saw_int == CTOOL_TRUE ||
              saw_float == CTOOL_TRUE || saw_double == CTOOL_TRUE || saw_signed == CTOOL_TRUE ||
              saw_unsigned == CTOOL_TRUE || long_count != 0u)) ||
            (saw_char == CTOOL_TRUE &&
             (saw_short == CTOOL_TRUE || saw_int == CTOOL_TRUE || saw_float == CTOOL_TRUE ||
              saw_double == CTOOL_TRUE || long_count != 0u)) ||
            (saw_short == CTOOL_TRUE && (saw_char == CTOOL_TRUE || saw_float == CTOOL_TRUE ||
                                         saw_double == CTOOL_TRUE || long_count != 0u)) ||
            (saw_float == CTOOL_TRUE &&
             (saw_int == CTOOL_TRUE || saw_double == CTOOL_TRUE || saw_signed == CTOOL_TRUE ||
              saw_unsigned == CTOOL_TRUE || long_count != 0u)) ||
            (saw_double == CTOOL_TRUE && (saw_int == CTOOL_TRUE || saw_signed == CTOOL_TRUE ||
                                          saw_unsigned == CTOOL_TRUE || long_count > 1u))) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                       "declaration has an invalid scalar specifier combination");
        }
        if (saw_void == CTOOL_TRUE) {
            kind = CTOOL_C_TYPE_VOID;
        } else if (saw_bool == CTOOL_TRUE) {
            kind = CTOOL_C_TYPE_BOOL;
        } else if (saw_char == CTOOL_TRUE) {
            kind = saw_unsigned == CTOOL_TRUE
                       ? CTOOL_C_TYPE_UNSIGNED_CHAR
                       : (saw_signed == CTOOL_TRUE ? CTOOL_C_TYPE_SIGNED_CHAR : CTOOL_C_TYPE_CHAR);
        } else if (saw_short == CTOOL_TRUE) {
            kind = saw_unsigned == CTOOL_TRUE ? CTOOL_C_TYPE_UNSIGNED_SHORT
                                              : CTOOL_C_TYPE_SIGNED_SHORT;
        } else if (saw_float == CTOOL_TRUE) {
            kind = CTOOL_C_TYPE_FLOAT;
        } else if (saw_double == CTOOL_TRUE) {
            kind = long_count == 1u ? CTOOL_C_TYPE_LONG_DOUBLE : CTOOL_C_TYPE_DOUBLE;
        } else if (long_count == 2u) {
            kind = saw_unsigned == CTOOL_TRUE ? CTOOL_C_TYPE_UNSIGNED_LONG_LONG
                                              : CTOOL_C_TYPE_SIGNED_LONG_LONG;
        } else if (long_count == 1u) {
            kind =
                saw_unsigned == CTOOL_TRUE ? CTOOL_C_TYPE_UNSIGNED_LONG : CTOOL_C_TYPE_SIGNED_LONG;
        } else {
            kind = saw_unsigned == CTOOL_TRUE ? CTOOL_C_TYPE_UNSIGNED_INT : CTOOL_C_TYPE_SIGNED_INT;
        }
        status = cfront_scalar_type(context, kind, first, &typedef_type);
        if (status != CTOOL_OK) {
            return cfront_storage_failure(context, status);
        }
    }
    {
        ctool_u32 underlying;
        ctool_u32 inherited_qualifiers;
        ctool_c_type_node_t underlying_node;
        status = cfront_underlying_type(context, typedef_type, &underlying, &inherited_qualifiers,
                                        &underlying_node);
        (void)underlying;
        (void)inherited_qualifiers;
        if (status != CTOOL_OK) {
            return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                       first, "declaration base type is unavailable");
        }
        if (underlying_node.kind == CTOOL_C_TYPE_FUNCTION && qualifiers != 0u) {
            return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                       CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                       "function type cannot be qualified");
        }
        if ((qualifiers & CTOOL_C_QUAL_RESTRICT) != 0u) {
            ctool_u32 referenced;
            ctool_u32 referenced_qualifiers;
            ctool_c_type_node_t referenced_node;
            if (underlying_node.kind != CTOOL_C_TYPE_POINTER) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                           "restrict qualifier requires a pointer type");
            }
            status = cfront_underlying_type(context, underlying_node.referenced_type, &referenced,
                                            &referenced_qualifiers, &referenced_node);
            (void)referenced;
            (void)referenced_qualifiers;
            if (status != CTOOL_OK) {
                return cfront_emit_failure(context, CTOOL_ERR_INTERNAL, CTOOL_C_PARSE_DIAG_INTERNAL,
                                           first, "restrict-qualified referent is unavailable");
            }
            if (referenced_node.kind == CTOOL_C_TYPE_FUNCTION) {
                return cfront_emit_failure(context, CTOOL_ERR_INPUT,
                                           CTOOL_C_PARSE_DIAG_DECLARATION_SPECIFIERS, first,
                                           "restrict qualifier cannot apply to a function pointer");
            }
        }
    }
    status = cfront_qualified_type(context, typedef_type, qualifiers, first, &spec_out->type);
    if (status != CTOOL_OK) {
        return cfront_storage_failure(context, status);
    }
    return CTOOL_OK;
}
