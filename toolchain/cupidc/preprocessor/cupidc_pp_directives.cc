/**
 * @file cupidc_pp_directives.cc
 * @brief Apply directives and walk CupidC source files.
 *
 * Manages includes, conditional groups, packing, and presumed locations
 * while routing active source to macro expansion.
 */

#include "cupidc_pp_internal.h"

ctool_bool pp_token_is_identifier(const pp_token_t *token) {
    return token->kind == CTOOL_C_PP_TOKEN_IDENTIFIER ? CTOOL_TRUE : CTOOL_FALSE;
}

static pp_source_cache_t *pp_source_cache_find(pp_context_t *context, const ctool_path_t *path) {
    pp_source_cache_t *entry = context->sources;
    while (entry != (pp_source_cache_t *)0) {
        if (ctool_path_equal(&entry->source.path, path) == CTOOL_TRUE) {
            return entry;
        }
        entry = entry->next;
    }
    return (pp_source_cache_t *)0;
}

ctool_status_t pp_source_cache_add(pp_context_t *context, const ctool_source_t *source,
                                          pp_source_cache_t **entry_out) {
    pp_source_cache_t *entry;
    ctool_status_t status =
        ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*entry),
                               (ctool_u32)sizeof(void *), (void **)&entry);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC source cache storage limit exceeded");
        return status;
    }
    entry->source = *source;
    entry->tokens = (pp_token_t *)0;
    entry->token_count = 0u;
    entry->tokenized = CTOOL_FALSE;
    entry->entered = CTOOL_FALSE;
    entry->pragma_once = CTOOL_FALSE;
    entry->next = context->sources;
    context->sources = entry;
    *entry_out = entry;
    return CTOOL_OK;
}

static ctool_bool pp_token_is_directive_marker(const pp_token_t *token) {
    return token->at_line_start == CTOOL_TRUE &&
                   (pp_token_equal_literal(token, "#") == CTOOL_TRUE ||
                    pp_token_equal_literal(token, "%:") == CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_u32 pp_directive_end(const pp_token_t *tokens, ctool_u32 token_count,
                                  ctool_u32 begin) {
    ctool_u32 end = begin;
    while (end < token_count && tokens[end].at_line_start == CTOOL_FALSE) {
        end++;
    }
    return end;
}

ctool_status_t pp_directive_error(pp_context_t *context, const pp_token_t *marker,
                                         ctool_u32 code, const char *message) {
    pp_fail(context, CTOOL_ERR_INPUT, code, marker->location.line, marker->location.column,
            message);
    return CTOOL_ERR_INPUT;
}

static ctool_status_t pp_copy_token_range(pp_context_t *context, const pp_token_t *tokens,
                                          ctool_u32 count, pp_token_t **copy_out) {
    pp_token_t *copy;
    ctool_u32 index;
    ctool_status_t status;
    *copy_out = (pp_token_t *)0;
    if (count == 0u) {
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), count, (ctool_u32)sizeof(*copy),
                                    (ctool_u32)sizeof(void *), (void **)&copy);
    if (status != CTOOL_OK) {
        return status;
    }
    for (index = 0u; index < count; index++) {
        status = pp_presume_token(context, &tokens[index], &copy[index]);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    *copy_out = copy;
    return CTOOL_OK;
}

static ctool_status_t pp_function_macro_unsupported(pp_context_t *context, const pp_token_t *token,
                                                    ctool_u32 code, const char *message) {
    return pp_fail_at_token(context, CTOOL_ERR_UNSUPPORTED, code, token, message);
}

static ctool_status_t pp_handle_function_define(pp_context_t *context, const pp_token_t *marker,
                                                const pp_token_t *tokens, ctool_u32 name_index,
                                                ctool_u32 end) {
    ctool_string_t *parameters = (ctool_string_t *)0;
    pp_token_t *replacement = (pp_token_t *)0;
    ctool_u32 parameter_count = 0u;
    ctool_u32 parameter_index = 0u;
    ctool_u32 close = name_index + 2u;
    ctool_u32 index;
    ctool_u32 replacement_count;
    ctool_bool variadic = CTOOL_FALSE;
    ctool_status_t status;
    pp_token_t presumed_name;

    status = pp_presume_token(context, &tokens[name_index], &presumed_name);
    if (status != CTOOL_OK) {
        return status;
    }

    if (close > end) {
        return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                  "CupidC function macro parameter list is unterminated");
    }
    if (close < end && pp_token_equal_literal(&tokens[close], ")") == CTOOL_TRUE) {
        /* Empty parameter list. */
    } else {
        for (;;) {
            if (close >= end) {
                return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                          "CupidC function macro parameter list is unterminated");
            }
            if (pp_token_equal_literal(&tokens[close], "...") == CTOOL_TRUE) {
                variadic = CTOOL_TRUE;
                close++;
                if (close >= end || pp_token_equal_literal(&tokens[close], ")") == CTOOL_FALSE) {
                    return pp_fail_at_token(context, CTOOL_ERR_INPUT,
                                            CTOOL_C_PP_DIAG_MACRO_DEFINITION, &tokens[close - 1u],
                                            "CupidC variadic ellipsis must end the parameter list");
                }
                break;
            }
            if (tokens[close].kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
                pp_name_is_variadic_identifier(tokens[close].spelling) == CTOOL_TRUE) {
                return pp_fail_at_token(
                    context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, &tokens[close],
                    "CupidC __VA_ARGS__ is reserved for variadic macro replacement lists");
            }
            if (pp_token_is_identifier(&tokens[close]) == CTOOL_FALSE) {
                return pp_fail_at_token(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                        &tokens[close],
                                        "CupidC macro parameter must be an identifier");
            }
            if (parameter_count == PP_MACRO_PARAMETER_LIMIT) {
                return pp_fail_at_token(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT,
                                        &tokens[close], "CupidC macro parameter limit exceeded");
            }
            parameter_count++;
            close++;
            if (close >= end) {
                return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                          "CupidC function macro parameter list is unterminated");
            }
            if (pp_token_equal_literal(&tokens[close], ")") == CTOOL_TRUE) {
                break;
            }
            if (pp_token_equal_literal(&tokens[close], "...") == CTOOL_TRUE) {
                return pp_function_macro_unsupported(
                    context, &tokens[close], CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                    "CupidC named GNU variadic parameters are not implemented yet");
            }
            if (pp_token_equal_literal(&tokens[close], ",") == CTOOL_FALSE) {
                return pp_fail_at_token(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                        &tokens[close],
                                        "CupidC macro parameters require comma separators");
            }
            close++;
        }
    }

    if (parameter_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), parameter_count,
                                        (ctool_u32)sizeof(*parameters), (ctool_u32)sizeof(void *),
                                        (void **)&parameters);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, presumed_name.location.line,
                    presumed_name.location.column, "CupidC macro parameter storage limit exceeded");
            return status;
        }
    }
    index = name_index + 2u;
    while (parameter_index < parameter_count) {
        ctool_u32 previous;
        parameters[parameter_index] = tokens[index].spelling;
        for (previous = 0u; previous < parameter_index; previous++) {
            if (pp_string_equal(parameters[previous], parameters[parameter_index]) == CTOOL_TRUE) {
                return pp_fail_at_token(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                        &tokens[index],
                                        "CupidC macro parameter name is duplicated");
            }
        }
        parameter_index++;
        index++;
        if (parameter_index < parameter_count) {
            index++;
        }
    }

    replacement_count = end - close - 1u;
    status = pp_copy_token_range(context, tokens + close + 1u, replacement_count, &replacement);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, presumed_name.location.line,
                presumed_name.location.column, "CupidC macro replacement storage limit exceeded");
        return status;
    }
    return pp_define_macro(context, tokens[name_index].spelling, CTOOL_TRUE, parameters,
                           parameter_count, variadic, replacement, replacement_count,
                           presumed_name.location.line, presumed_name.location.column);
}

static ctool_status_t pp_handle_define(pp_context_t *context, const pp_token_t *marker,
                                       const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end) {
    pp_token_t *replacement = (pp_token_t *)0;
    pp_token_t presumed_name;
    ctool_u32 replacement_count;
    ctool_status_t status;
    if (begin >= end || pp_token_is_identifier(&tokens[begin]) == CTOOL_FALSE) {
        return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                  "CupidC #define requires a macro name");
    }
    if (begin + 1u < end && pp_token_equal_literal(&tokens[begin + 1u], "(") == CTOOL_TRUE &&
        tokens[begin + 1u].leading_space == CTOOL_FALSE) {
        return pp_handle_function_define(context, marker, tokens, begin, end);
    }
    status = pp_presume_token(context, &tokens[begin], &presumed_name);
    if (status != CTOOL_OK) {
        return status;
    }
    replacement_count = end - begin - 1u;
    status = pp_copy_token_range(context, tokens + begin + 1u, replacement_count, &replacement);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, presumed_name.location.line,
                presumed_name.location.column, "CupidC macro replacement storage limit exceeded");
        return status;
    }
    return pp_define_object_macro(context, tokens[begin].spelling, replacement, replacement_count,
                                  presumed_name.location.line, presumed_name.location.column);
}

static ctool_status_t pp_handle_undef(pp_context_t *context, const pp_token_t *marker,
                                      const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end) {
    if (end - begin != 1u || pp_token_is_identifier(&tokens[begin]) == CTOOL_FALSE) {
        return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                                  "CupidC #undef requires one macro name");
    }
    {
        pp_token_t presumed_name;
        ctool_status_t status = pp_presume_token(context, &tokens[begin], &presumed_name);
        if (status != CTOOL_OK) {
            return status;
        }
        return pp_undefine_macro(context, tokens[begin].spelling, presumed_name.location.line,
                                 presumed_name.location.column);
    }
}

static ctool_status_t pp_pragma_pack_error(pp_context_t *context, const pp_token_t *marker,
                                           ctool_status_t status, const char *message) {
    pp_fail(context, status, CTOOL_C_PP_DIAG_PRAGMA_PACK, marker->location.line,
            marker->location.column, message);
    return status;
}

static ctool_bool pp_pragma_pack_alignment(const pp_token_t *token, ctool_u32 *alignment_out) {
    ctool_string_t text = token->spelling;
    ctool_u32 index = 0u;
    ctool_u32 base = 10u;
    ctool_u32 value = 0u;
    ctool_bool have_digit = CTOOL_FALSE;
    ctool_bool saw_u_suffix = CTOOL_FALSE;
    if (token->kind != CTOOL_C_PP_TOKEN_NUMBER) {
        return CTOOL_FALSE;
    }
    if (text.size == 0u) {
        return CTOOL_FALSE;
    }
    if (text.data[0] == '0') {
        have_digit = CTOOL_TRUE;
        index = 1u;
        base = 8u;
        if (index < text.size && (text.data[index] == 'x' || text.data[index] == 'X')) {
            base = 16u;
            have_digit = CTOOL_FALSE;
            index++;
        }
    }
    while (index < text.size) {
        ctool_i32 digit = pp_integer_digit_value(text.data[index]);
        if (digit < 0 || (ctool_u32)digit >= base) {
            break;
        }
        have_digit = CTOOL_TRUE;
        if (value > (16u - (ctool_u32)digit) / base) {
            return CTOOL_FALSE;
        }
        value = value * base + (ctool_u32)digit;
        index++;
    }
    if (have_digit == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (index < text.size && pp_integer_is_u_suffix(text.data[index]) == CTOOL_TRUE) {
        saw_u_suffix = CTOOL_TRUE;
        index++;
    }
    if (index < text.size && pp_integer_is_l_suffix(text.data[index]) == CTOOL_TRUE) {
        char first = text.data[index];
        index++;
        if (index < text.size && text.data[index] == first) {
            index++;
        }
    }
    if (saw_u_suffix == CTOOL_FALSE && index < text.size &&
        pp_integer_is_u_suffix(text.data[index]) == CTOOL_TRUE) {
        index++;
    }
    if (index != text.size ||
        (value != 0u && value != 1u && value != 2u && value != 4u && value != 8u && value != 16u)) {
        return CTOOL_FALSE;
    }
    *alignment_out = value;
    return CTOOL_TRUE;
}

static ctool_status_t pp_pragma_pack_push(pp_context_t *context, const pp_token_t *marker,
                                          ctool_bool named, ctool_string_t name,
                                          ctool_bool changes_alignment, ctool_u32 alignment) {
    pp_pack_frame_t *frame;
    ctool_status_t status;
    if (context->pack_depth == PP_PRAGMA_PACK_DEPTH_LIMIT) {
        return pp_pragma_pack_error(context, marker, CTOOL_ERR_LIMIT,
                                    "CupidC #pragma pack stack limit exceeded");
    }
    frame = context->free_pack_frames;
    if (frame != (pp_pack_frame_t *)0) {
        context->free_pack_frames = frame->next;
    } else {
        status =
            ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*frame),
                                   (ctool_u32)sizeof(void *), (void **)&frame);
        if (status != CTOOL_OK) {
            return pp_pragma_pack_error(context, marker, status,
                                        "CupidC #pragma pack stack storage limit exceeded");
        }
    }
    frame->saved_alignment = context->pack_alignment;
    frame->name = name;
    frame->named = named;
    frame->next = context->pack_stack;
    context->pack_stack = frame;
    context->pack_depth++;
    if (changes_alignment == CTOOL_TRUE) {
        context->pack_alignment = alignment;
    }
    return CTOOL_OK;
}

static void pp_pragma_pack_recycle_top(pp_context_t *context) {
    pp_pack_frame_t *frame = context->pack_stack;
    context->pack_alignment = frame->saved_alignment;
    context->pack_stack = frame->next;
    context->pack_depth--;
    frame->next = context->free_pack_frames;
    context->free_pack_frames = frame;
}

static ctool_status_t pp_pragma_pack_pop(pp_context_t *context, const pp_token_t *marker,
                                         ctool_bool named, ctool_string_t name) {
    pp_pack_frame_t *target = context->pack_stack;
    if (named == CTOOL_TRUE) {
        while (
            target != (pp_pack_frame_t *)0 &&
            (target->named == CTOOL_FALSE || pp_string_equal(target->name, name) == CTOOL_FALSE)) {
            target = target->next;
        }
    }
    if (target == (pp_pack_frame_t *)0) {
        return pp_pragma_pack_error(context, marker, CTOOL_ERR_INPUT,
                                    named == CTOOL_TRUE
                                        ? "CupidC #pragma pack pop name has no matching push"
                                        : "CupidC #pragma pack pop has no matching push");
    }
    for (;;) {
        ctool_bool reached_target = context->pack_stack == target ? CTOOL_TRUE : CTOOL_FALSE;
        pp_pragma_pack_recycle_top(context);
        if (reached_target == CTOOL_TRUE) {
            break;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t pp_handle_pragma_pack(pp_context_t *context, const pp_token_t *marker,
                                            const pp_token_t *tokens, ctool_u32 begin,
                                            ctool_u32 end) {
    ctool_u32 inner_begin;
    ctool_u32 inner_end;
    ctool_u32 inner_count;
    ctool_u32 alignment = 0u;
    ctool_string_t no_name = {(const char *)0, 0u};
    if (end - begin < 2u || pp_token_equal_literal(&tokens[begin], "(") == CTOOL_FALSE ||
        pp_token_equal_literal(&tokens[end - 1u], ")") == CTOOL_FALSE) {
        return pp_pragma_pack_error(context, marker, CTOOL_ERR_INPUT,
                                    "CupidC #pragma pack requires a parenthesized action");
    }
    inner_begin = begin + 1u;
    inner_end = end - 1u;
    inner_count = inner_end - inner_begin;
    if (inner_count == 0u) {
        context->pack_alignment = 0u;
        return CTOOL_OK;
    }
    if (inner_count == 1u) {
        if (pp_pragma_pack_alignment(&tokens[inner_begin], &alignment) == CTOOL_TRUE) {
            context->pack_alignment = alignment;
            return CTOOL_OK;
        }
        if (pp_token_equal_literal(&tokens[inner_begin], "push") == CTOOL_TRUE) {
            return pp_pragma_pack_push(context, marker, CTOOL_FALSE, no_name, CTOOL_FALSE, 0u);
        }
        if (pp_token_equal_literal(&tokens[inner_begin], "pop") == CTOOL_TRUE) {
            return pp_pragma_pack_pop(context, marker, CTOOL_FALSE, no_name);
        }
        return pp_pragma_pack_error(context, marker, CTOOL_ERR_INPUT,
                                    "CupidC #pragma pack action or alignment is invalid");
    }
    if (inner_count == 3u && pp_token_equal_literal(&tokens[inner_begin + 1u], ",") == CTOOL_TRUE) {
        if (pp_token_equal_literal(&tokens[inner_begin], "push") == CTOOL_TRUE) {
            if (pp_pragma_pack_alignment(&tokens[inner_begin + 2u], &alignment) == CTOOL_TRUE) {
                return pp_pragma_pack_push(context, marker, CTOOL_FALSE, no_name, CTOOL_TRUE,
                                           alignment);
            }
            if (pp_token_is_identifier(&tokens[inner_begin + 2u]) == CTOOL_TRUE) {
                return pp_pragma_pack_push(context, marker, CTOOL_TRUE,
                                           tokens[inner_begin + 2u].spelling, CTOOL_FALSE, 0u);
            }
        } else if (pp_token_equal_literal(&tokens[inner_begin], "pop") == CTOOL_TRUE &&
                   pp_token_is_identifier(&tokens[inner_begin + 2u]) == CTOOL_TRUE) {
            return pp_pragma_pack_pop(context, marker, CTOOL_TRUE,
                                      tokens[inner_begin + 2u].spelling);
        }
        return pp_pragma_pack_error(context, marker, CTOOL_ERR_INPUT,
                                    "CupidC #pragma pack push or pop operands are invalid");
    }
    if (inner_count == 5u && pp_token_equal_literal(&tokens[inner_begin], "push") == CTOOL_TRUE &&
        pp_token_equal_literal(&tokens[inner_begin + 1u], ",") == CTOOL_TRUE &&
        pp_token_is_identifier(&tokens[inner_begin + 2u]) == CTOOL_TRUE &&
        pp_token_equal_literal(&tokens[inner_begin + 3u], ",") == CTOOL_TRUE &&
        pp_pragma_pack_alignment(&tokens[inner_begin + 4u], &alignment) == CTOOL_TRUE) {
        return pp_pragma_pack_push(context, marker, CTOOL_TRUE, tokens[inner_begin + 2u].spelling,
                                   CTOOL_TRUE, alignment);
    }
    return pp_pragma_pack_error(context, marker, CTOOL_ERR_INPUT,
                                "CupidC #pragma pack syntax is invalid");
}

static ctool_status_t pp_handle_pragma(pp_context_t *context, const pp_token_t *marker,
                                       const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end) {
    if (begin < end && pp_token_equal_literal(&tokens[begin], "once") == CTOOL_TRUE) {
        if (end - begin != 1u) {
            return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_DIRECTIVE,
                                      "CupidC #pragma once has trailing tokens");
        }
        if (context->source_entry == (pp_source_cache_t *)0) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_DIRECTIVE, marker->location.line,
                    marker->location.column, "CupidC #pragma once has no active source");
            return CTOOL_ERR_INTERNAL;
        }
        context->source_entry->pragma_once = CTOOL_TRUE;
        return CTOOL_OK;
    }
    if (begin < end && pp_token_equal_literal(&tokens[begin], "pack") == CTOOL_TRUE) {
        return pp_handle_pragma_pack(context, marker, tokens, begin + 1u, end);
    }
    pp_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PP_DIAG_DIRECTIVE, marker->location.line,
            marker->location.column, "CupidC pragma is not implemented yet");
    return CTOOL_ERR_UNSUPPORTED;
}

static ctool_status_t pp_handle_cupid_exe(pp_context_t *context, const pp_token_t *marker,
                                          const pp_token_t *name, const pp_token_t *tokens,
                                          ctool_u32 begin, ctool_u32 directive_end,
                                          ctool_u32 expansion_end) {
    pp_token_t exe_token;
    ctool_status_t status;
    if (context->request->mode != CTOOL_C_PP_MODE_CUPID) {
        pp_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PP_DIAG_CUPID_EXE, marker->location.line,
                marker->location.column, "CupidC #exe requires Cupid language mode");
        return CTOOL_ERR_UNSUPPORTED;
    }
    if (begin == directive_end || pp_token_equal_literal(&tokens[begin], "{") == CTOOL_FALSE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_CUPID_EXE, marker->location.line,
                marker->location.column, "CupidC #exe requires a raw opening brace");
        return CTOOL_ERR_INPUT;
    }
    exe_token = *name;
    exe_token.kind = CTOOL_C_PP_TOKEN_CUPID_EXE;
    exe_token.location = marker->location;
    exe_token.physical_location = marker->physical_location;
    exe_token.pack_alignment = context->pack_alignment;
    exe_token.following_physical_line = 0u;
    exe_token.leading_space = CTOOL_FALSE;
    exe_token.at_line_start = CTOOL_FALSE;
    exe_token.header_name = CTOOL_FALSE;
    exe_token.location_presumed = CTOOL_TRUE;
    status = pp_output_append(context, &exe_token);
    if (status != CTOOL_OK) {
        return status;
    }
    return pp_emit_expanded_range(context, tokens + begin, expansion_end - begin);
}

static ctool_bool pp_token_is_angle_header_name(const pp_token_t *token) {
    return token->header_name == CTOOL_TRUE && token->spelling.size >= 2u &&
                   token->spelling.data[0] == '<' &&
                   token->spelling.data[token->spelling.size - 1u] == '>'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool pp_token_is_include_string(const pp_token_t *token) {
    return token->kind == CTOOL_C_PP_TOKEN_STRING && token->spelling.size >= 2u &&
                   token->spelling.data[0] == '"' &&
                   token->spelling.data[token->spelling.size - 1u] == '"'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_status_t pp_include_spelling(pp_context_t *context, const pp_token_t *marker,
                                          const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end,
                                          ctool_bool *quoted_out, ctool_string_t *spelling_out) {
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark;
    ctool_u32 saved_expansion_node_count;
    pp_expand_list_t work;
    pp_expand_list_t expanded;
    pp_expand_node_t *node;
    ctool_u32 index;
    ctool_u32 spelling_size = 0u;
    ctool_status_t status = CTOOL_OK;
    ctool_status_t rewound;
    if (begin > end) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_INCLUDE_PATH, marker->location.line,
                marker->location.column, "CupidC include operand range is invalid");
        return CTOOL_ERR_INTERNAL;
    }
    if (end - begin == 1u && pp_token_is_angle_header_name(&tokens[begin]) == CTOOL_TRUE) {
        if (tokens[begin].spelling.size == 2u) {
            return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                      "CupidC angle include path is empty");
        }
        spelling_out->data = tokens[begin].spelling.data + 1u;
        spelling_out->size = tokens[begin].spelling.size - 2u;
        *quoted_out = CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (end - begin == 1u && pp_token_is_include_string(&tokens[begin]) == CTOOL_TRUE) {
        if (tokens[begin].spelling.size == 2u) {
            return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                      "CupidC quoted include path is empty");
        }
        spelling_out->data = tokens[begin].spelling.data + 1u;
        spelling_out->size = tokens[begin].spelling.size - 2u;
        *quoted_out = CTOOL_TRUE;
        return CTOOL_OK;
    }

    if (context->include_operand == (char *)0) {
        status = ctool_arena_alloc_zero(arena, ctool_job_limits(context->job)->path_bytes,
                                        (ctool_u32)sizeof(*context->include_operand),
                                        (ctool_u32)sizeof(*context->include_operand),
                                        (void **)&context->include_operand);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column, "CupidC include operand storage limit exceeded");
            return status;
        }
    }

    mark = ctool_arena_mark(arena);
    saved_expansion_node_count = context->expansion_node_count;
    pp_expand_list_zero(&work);
    pp_expand_list_zero(&expanded);
    for (index = begin; index < end; index++) {
        pp_token_t token;
        status = pp_presume_token(context, &tokens[index], &token);
        if (status != CTOOL_OK) {
            break;
        }
        status = pp_expand_list_append_copy(context, &work, &token, (const pp_hide_t *)0);
        if (status != CTOOL_OK) {
            break;
        }
        work.tail->token.pack_alignment = context->pack_alignment;
    }
    if (index == end) {
        status = pp_expand_work(context, &work, &expanded);
    }
    if (status == CTOOL_OK && expanded.head != (pp_expand_node_t *)0 &&
        expanded.head == expanded.tail &&
        pp_token_is_angle_header_name(&expanded.head->token) == CTOOL_TRUE) {
        ctool_string_t inner;
        inner.data = expanded.head->token.spelling.data + 1u;
        inner.size = expanded.head->token.spelling.size - 2u;
        if (inner.size == 0u) {
            status = pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                        "CupidC angle include path is empty");
        } else if (inner.size > ctool_job_limits(context->job)->path_bytes) {
            pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column, "CupidC expanded include path is too large");
            status = CTOOL_ERR_LIMIT;
        } else {
            pp_copy_characters(context->include_operand, inner);
            spelling_size = inner.size;
            *quoted_out = CTOOL_FALSE;
        }
    } else if (status == CTOOL_OK && expanded.head != (pp_expand_node_t *)0 &&
               expanded.head == expanded.tail &&
               pp_token_is_include_string(&expanded.head->token) == CTOOL_TRUE) {
        ctool_string_t inner;
        inner.data = expanded.head->token.spelling.data + 1u;
        inner.size = expanded.head->token.spelling.size - 2u;
        if (inner.size == 0u) {
            status = pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                        "CupidC quoted include path is empty");
        } else if (inner.size > ctool_job_limits(context->job)->path_bytes) {
            pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column, "CupidC expanded include path is too large");
            status = CTOOL_ERR_LIMIT;
        } else {
            pp_copy_characters(context->include_operand, inner);
            spelling_size = inner.size;
            *quoted_out = CTOOL_TRUE;
        }
    } else if (status == CTOOL_OK && expanded.head != (pp_expand_node_t *)0 &&
               pp_token_equal_literal(&expanded.head->token, "<") == CTOOL_TRUE) {
        /* C leaves reconstruction implementation-defined. Preserve each
         * surviving token separation as one space, matching GCC and Clang. */
        node = expanded.head->next;
        while (node != (pp_expand_node_t *)0 &&
               pp_token_equal_literal(&node->token, ">") == CTOOL_FALSE) {
            ctool_u32 separation = node->token.leading_space == CTOOL_TRUE ? 1u : 0u;
            if (separation > ctool_job_limits(context->job)->path_bytes - spelling_size ||
                node->token.spelling.size >
                    ctool_job_limits(context->job)->path_bytes - spelling_size - separation) {
                pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                        marker->location.column, "CupidC expanded include path is too large");
                status = CTOOL_ERR_LIMIT;
                break;
            }
            if (separation != 0u) {
                context->include_operand[spelling_size] = ' ';
                spelling_size++;
            }
            if (node->token.spelling.size != 0u) {
                pp_copy_characters(context->include_operand + spelling_size, node->token.spelling);
                spelling_size += node->token.spelling.size;
            }
            node = node->next;
        }
        if (status == CTOOL_OK && node != (pp_expand_node_t *)0 &&
            pp_token_equal_literal(&node->token, ">") == CTOOL_TRUE && node == expanded.tail) {
            if (node->token.leading_space == CTOOL_TRUE) {
                if (spelling_size == ctool_job_limits(context->job)->path_bytes) {
                    pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                            marker->location.column, "CupidC expanded include path is too large");
                    status = CTOOL_ERR_LIMIT;
                } else {
                    context->include_operand[spelling_size] = ' ';
                    spelling_size++;
                }
            }
            if (status == CTOOL_OK && spelling_size == 0u) {
                status = pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                            "CupidC angle include path is empty");
            }
            if (status == CTOOL_OK) {
                *quoted_out = CTOOL_FALSE;
            }
        } else if (status == CTOOL_OK) {
            status = pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                        "CupidC macro-expanded #include has an invalid angle form");
        }
    } else if (status == CTOOL_OK) {
        status = pp_directive_error(context, marker, CTOOL_C_PP_DIAG_INCLUDE_PATH,
                                    "CupidC macro-expanded #include requires \"path\" or <path>");
    }
    if (status == CTOOL_OK) {
        spelling_out->data = context->include_operand;
        spelling_out->size = spelling_size;
    }
    context->expansion_node_count = saved_expansion_node_count;
    rewound = ctool_arena_rewind(arena, mark);
    if (rewound != CTOOL_OK) {
        if (status == CTOOL_OK) {
            pp_fail(context, rewound, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column,
                    "CupidC include expansion scratch could not be rewound");
        }
        return rewound;
    }
    return status;
}

static ctool_status_t pp_try_include(pp_context_t *context, const ctool_path_t *base,
                                     ctool_string_t spelling, ctool_source_t *source_out,
                                     ctool_bool *found_out) {
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark = ctool_arena_mark(arena);
    ctool_path_t path;
    pp_source_cache_t *cached;
    ctool_status_t status;
    *found_out = CTOOL_FALSE;
    status = ctool_path_resolve(arena, base, spelling, ctool_job_limits(context->job)->path_bytes,
                                &path);
    if (status == CTOOL_OK) {
        cached = pp_source_cache_find(context, &path);
        if (cached != (pp_source_cache_t *)0) {
            *source_out = cached->source;
            *found_out = CTOOL_TRUE;
            (void)ctool_arena_rewind(arena, mark);
            return CTOOL_OK;
        }
        status = ctool_job_load_source(context->job, &path, source_out);
    }
    if (status == CTOOL_ERR_NOT_FOUND) {
        (void)ctool_arena_rewind(arena, mark);
        return CTOOL_OK;
    }
    if (status != CTOOL_OK) {
        (void)ctool_arena_rewind(arena, mark);
        return status;
    }
    *found_out = CTOOL_TRUE;
    return CTOOL_OK;
}

static ctool_status_t pp_enter_include(pp_context_t *context, const pp_token_t *marker,
                                       const ctool_source_t *source) {
    ctool_status_t status;
    if (context->include_depth == PP_INCLUDE_DEPTH_LIMIT) {
        pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_INCLUDE_DEPTH, marker->location.line,
                marker->location.column, "CupidC include depth limit exceeded");
        return CTOOL_ERR_LIMIT;
    }
    context->include_depth++;
    status = pp_process_source(context, source);
    context->include_depth--;
    return status;
}

static ctool_u32 pp_include_diagnostic_code(ctool_status_t status) {
    if (status == CTOOL_ERR_LIMIT || status == CTOOL_ERR_OVERFLOW ||
        status == CTOOL_ERR_NO_MEMORY) {
        return CTOOL_C_PP_DIAG_LIMIT;
    }
    return CTOOL_C_PP_DIAG_INCLUDE_PATH;
}

static ctool_status_t pp_handle_include(pp_context_t *context, const pp_token_t *marker,
                                        const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end) {
    ctool_bool quoted;
    ctool_string_t spelling;
    ctool_path_t parent;
    ctool_source_t included;
    ctool_bool found;
    ctool_u32 index;
    ctool_status_t status =
        pp_include_spelling(context, marker, tokens, begin, end, &quoted, &spelling);
    if (status != CTOOL_OK) {
        return status;
    }
    if (quoted == CTOOL_TRUE) {
        status = ctool_path_parent(&context->source->path, &parent);
        if (status == CTOOL_OK) {
            status = pp_try_include(context, &parent, spelling, &included, &found);
        }
        if (status != CTOOL_OK) {
            pp_fail(context, status, pp_include_diagnostic_code(status), marker->location.line,
                    marker->location.column, "CupidC quoted include path could not be resolved");
            return status;
        }
        if (found == CTOOL_TRUE) {
            return pp_enter_include(context, marker, &included);
        }
    }
    for (index = 0u; index < context->request->include_root_count; index++) {
        const ctool_c_pp_include_root_t *root = &context->request->include_roots[index];
        ctool_u32 required =
            quoted == CTOOL_TRUE ? CTOOL_C_PP_INCLUDE_QUOTED : CTOOL_C_PP_INCLUDE_ANGLE;
        if ((root->forms & required) == 0u) {
            continue;
        }
        status = pp_try_include(context, &root->directory, spelling, &included, &found);
        if (status != CTOOL_OK) {
            pp_fail(context, status, pp_include_diagnostic_code(status), marker->location.line,
                    marker->location.column, "CupidC include root could not be searched");
            return status;
        }
        if (found == CTOOL_TRUE) {
            return pp_enter_include(context, marker, &included);
        }
    }
    pp_fail(context, CTOOL_ERR_NOT_FOUND, CTOOL_C_PP_DIAG_INCLUDE_NOT_FOUND, marker->location.line,
            marker->location.column, "CupidC include file was not found");
    return CTOOL_ERR_NOT_FOUND;
}

static ctool_status_t pp_line_error(pp_context_t *context, const pp_token_t *marker,
                                    const char *message) {
    pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_LINE, marker->location.line,
            marker->location.column, message);
    return CTOOL_ERR_INPUT;
}

static ctool_i32 pp_line_hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return (ctool_i32)(character - '0');
    }
    if (character >= 'a' && character <= 'f') {
        return (ctool_i32)(character - 'a') + 10;
    }
    if (character >= 'A' && character <= 'F') {
        return (ctool_i32)(character - 'A') + 10;
    }
    return -1;
}

static ctool_status_t pp_line_append_byte(pp_context_t *context, const pp_token_t *marker,
                                          ctool_u32 capacity, ctool_u32 *size, ctool_u8 value) {
    if (*size == capacity) {
        pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                marker->location.column,
                "CupidC #line presumed source name exceeds the path limit");
        return CTOOL_ERR_LIMIT;
    }
    context->line_operand[*size] = (char)value;
    (*size)++;
    return CTOOL_OK;
}

static ctool_status_t pp_line_append_utf8(pp_context_t *context, const pp_token_t *marker,
                                          ctool_u32 capacity, ctool_u32 *size, ctool_u32 value) {
    ctool_status_t status;
    if (value <= 0x7fu) {
        return pp_line_append_byte(context, marker, capacity, size, (ctool_u8)value);
    }
    if (value <= 0x7ffu) {
        status =
            pp_line_append_byte(context, marker, capacity, size, (ctool_u8)(0xc0u | (value >> 6u)));
        if (status == CTOOL_OK) {
            status = pp_line_append_byte(context, marker, capacity, size,
                                         (ctool_u8)(0x80u | (value & 0x3fu)));
        }
        return status;
    }
    if (value <= 0xffffu) {
        status = pp_line_append_byte(context, marker, capacity, size,
                                     (ctool_u8)(0xe0u | (value >> 12u)));
        if (status == CTOOL_OK) {
            status = pp_line_append_byte(context, marker, capacity, size,
                                         (ctool_u8)(0x80u | ((value >> 6u) & 0x3fu)));
        }
        if (status == CTOOL_OK) {
            status = pp_line_append_byte(context, marker, capacity, size,
                                         (ctool_u8)(0x80u | (value & 0x3fu)));
        }
        return status;
    }
    status =
        pp_line_append_byte(context, marker, capacity, size, (ctool_u8)(0xf0u | (value >> 18u)));
    if (status == CTOOL_OK) {
        status = pp_line_append_byte(context, marker, capacity, size,
                                     (ctool_u8)(0x80u | ((value >> 12u) & 0x3fu)));
    }
    if (status == CTOOL_OK) {
        status = pp_line_append_byte(context, marker, capacity, size,
                                     (ctool_u8)(0x80u | ((value >> 6u) & 0x3fu)));
    }
    if (status == CTOOL_OK) {
        status = pp_line_append_byte(context, marker, capacity, size,
                                     (ctool_u8)(0x80u | (value & 0x3fu)));
    }
    return status;
}

static ctool_status_t pp_line_decode_name(pp_context_t *context, const pp_token_t *marker,
                                          const pp_token_t *token, ctool_u32 *size_out) {
    ctool_string_t text = token->spelling;
    ctool_u32 capacity = ctool_job_limits(context->job)->path_bytes;
    ctool_u32 index = 1u;
    ctool_u32 end = text.size - 1u;
    ctool_u32 size = 0u;
    ctool_status_t status = CTOOL_OK;
    while (index < end && status == CTOOL_OK) {
        ctool_u32 value;
        char character = text.data[index++];
        if (character != '\\') {
            status = pp_line_append_byte(context, marker, capacity, &size, (ctool_u8)character);
            continue;
        }
        if (index == end) {
            return pp_line_error(context, marker, "CupidC #line source-name escape is incomplete");
        }
        character = text.data[index++];
        if (character == '\'' || character == '"' || character == '?' || character == '\\') {
            value = (ctool_u32)(ctool_u8)character;
        } else if (character == 'a') {
            value = 7u;
        } else if (character == 'b') {
            value = 8u;
        } else if (character == 'f') {
            value = 12u;
        } else if (character == 'n') {
            value = 10u;
        } else if (character == 'r') {
            value = 13u;
        } else if (character == 't') {
            value = 9u;
        } else if (character == 'v') {
            value = 11u;
        } else if (character >= '0' && character <= '7') {
            ctool_u32 count = 1u;
            value = (ctool_u32)(character - '0');
            while (index < end && count < 3u && text.data[index] >= '0' &&
                   text.data[index] <= '7') {
                value = value * 8u + (ctool_u32)(text.data[index] - '0');
                index++;
                count++;
            }
        } else if (character == 'x') {
            ctool_bool have_digit = CTOOL_FALSE;
            value = 0u;
            while (index < end) {
                ctool_i32 digit = pp_line_hex_digit(text.data[index]);
                if (digit < 0) {
                    break;
                }
                have_digit = CTOOL_TRUE;
                if (value > (0xffu - (ctool_u32)digit) / 16u) {
                    return pp_line_error(
                        context, marker,
                        "CupidC #line hexadecimal source-name escape is out of range");
                }
                value = value * 16u + (ctool_u32)digit;
                index++;
            }
            if (have_digit == CTOOL_FALSE) {
                return pp_line_error(context, marker,
                                     "CupidC #line hexadecimal source-name escape has no digits");
            }
        } else if (character == 'u' || character == 'U') {
            ctool_u32 digits = character == 'u' ? 4u : 8u;
            ctool_u32 count;
            value = 0u;
            if (end - index < digits) {
                return pp_line_error(context, marker,
                                     "CupidC #line universal source-name escape is short");
            }
            for (count = 0u; count < digits; count++) {
                ctool_i32 digit = pp_line_hex_digit(text.data[index]);
                if (digit < 0) {
                    return pp_line_error(context, marker,
                                         "CupidC #line universal source-name escape is invalid");
                }
                value = value * 16u + (ctool_u32)digit;
                index++;
            }
            if (value > 0x10ffffu || (value >= 0xd800u && value <= 0xdfffu) ||
                (value < 0x00a0u && value != 0x0024u && value != 0x0040u && value != 0x0060u)) {
                return pp_line_error(context, marker,
                                     "CupidC #line universal source-name value is invalid");
            }
            status = pp_line_append_utf8(context, marker, capacity, &size, value);
            continue;
        } else if (character == 'e' && context->request->gnu_extensions == CTOOL_TRUE) {
            value = 27u;
        } else {
            return pp_line_error(context, marker, "CupidC #line source-name escape is invalid");
        }
        if (value > 0xffu) {
            return pp_line_error(context, marker,
                                 "CupidC #line source-name escape is out of range");
        }
        status = pp_line_append_byte(context, marker, capacity, &size, (ctool_u8)value);
    }
    if (status == CTOOL_OK) {
        *size_out = size;
    }
    return status;
}

static ctool_status_t pp_line_number(pp_context_t *context, const pp_token_t *marker,
                                     const pp_token_t *token, ctool_u32 *number_out) {
    ctool_u32 value = 0u;
    ctool_u32 index;
    if (token->kind != CTOOL_C_PP_TOKEN_NUMBER || token->spelling.size == 0u) {
        return pp_line_error(context, marker, "CupidC #line requires a decimal digit sequence");
    }
    for (index = 0u; index < token->spelling.size; index++) {
        ctool_u32 digit;
        if (token->spelling.data[index] < '0' || token->spelling.data[index] > '9') {
            return pp_line_error(context, marker, "CupidC #line requires a decimal digit sequence");
        }
        digit = (ctool_u32)(token->spelling.data[index] - '0');
        if (value > (2147483647u - digit) / 10u) {
            return pp_line_error(context, marker, "CupidC #line number must not exceed 2147483647");
        }
        value = value * 10u + digit;
    }
    if (value == 0u) {
        return pp_line_error(context, marker, "CupidC #line number must be positive");
    }
    *number_out = value;
    return CTOOL_OK;
}

static ctool_status_t pp_intern_presumed_name(pp_context_t *context, const pp_token_t *marker,
                                              ctool_u32 size, ctool_string_t *name_out) {
    pp_presumed_name_t *entry = context->presumed_names;
    ctool_string_t value;
    ctool_status_t status;
    value.data = context->line_operand;
    value.size = size;
    while (entry != (pp_presumed_name_t *)0) {
        if (pp_string_equal(entry->text, value) == CTOOL_TRUE) {
            *name_out = entry->text;
            return CTOOL_OK;
        }
        entry = entry->next;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*entry),
                                    (ctool_u32)sizeof(void *), (void **)&entry);
    if (status == CTOOL_OK) {
        status = ctool_arena_copy_string(ctool_job_arena(context->job), value, &entry->text);
    }
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                marker->location.column,
                "CupidC #line presumed source-name storage limit exceeded");
        return status;
    }
    entry->next = context->presumed_names;
    context->presumed_names = entry;
    *name_out = entry->text;
    return CTOOL_OK;
}

static ctool_status_t pp_expand_line_tokens(pp_context_t *context, const pp_token_t *tokens,
                                            ctool_u32 begin, ctool_u32 end,
                                            pp_expand_list_t *expanded_out) {
    pp_expand_list_t work;
    ctool_u32 index;
    ctool_status_t status;
    pp_expand_list_zero(&work);
    pp_expand_list_zero(expanded_out);
    for (index = begin; index < end; index++) {
        pp_token_t token;
        status = pp_presume_token(context, &tokens[index], &token);
        if (status != CTOOL_OK) {
            return status;
        }
        status = pp_expand_list_append_copy(context, &work, &token, (const pp_hide_t *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        work.tail->token.pack_alignment = context->pack_alignment;
    }
    return pp_expand_work(context, &work, expanded_out);
}

static ctool_status_t pp_handle_line(pp_context_t *context, const pp_token_t *marker,
                                     const pp_token_t *tokens, ctool_u32 begin, ctool_u32 end) {
    ctool_arena_t *arena = ctool_job_arena(context->job);
    ctool_arena_mark_t mark;
    pp_expand_list_t expanded;
    pp_expand_node_t *number_token;
    pp_expand_node_t *name_token;
    ctool_u32 saved_expansion_node_count;
    ctool_u32 number = 0u;
    ctool_u32 name_size = 0u;
    ctool_string_t presumed_name;
    ctool_bool have_name = CTOOL_FALSE;
    ctool_status_t status;
    ctool_status_t rewound;
    if (context->location_frame == (pp_location_frame_t *)0 ||
        marker->following_physical_line == 0u) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_LINE, marker->location.line,
                marker->location.column, "CupidC #line has no physical source-line anchor");
        return CTOOL_ERR_INTERNAL;
    }
    if (context->line_operand == (char *)0) {
        status = ctool_arena_alloc_zero(arena, ctool_job_limits(context->job)->path_bytes,
                                        (ctool_u32)sizeof(*context->line_operand),
                                        (ctool_u32)sizeof(*context->line_operand),
                                        (void **)&context->line_operand);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column, "CupidC #line source-name scratch limit exceeded");
            return status;
        }
    }
    mark = ctool_arena_mark(arena);
    saved_expansion_node_count = context->expansion_node_count;
    status = pp_expand_line_tokens(context, tokens, begin, end, &expanded);
    number_token = expanded.head;
    name_token = number_token != (pp_expand_node_t *)0 ? number_token->next : (pp_expand_node_t *)0;
    if (status == CTOOL_OK && number_token == (pp_expand_node_t *)0) {
        status = pp_line_error(context, marker, "CupidC #line requires a line number");
    }
    if (status == CTOOL_OK) {
        status = pp_line_number(context, marker, &number_token->token, &number);
    }
    if (status == CTOOL_OK && name_token != (pp_expand_node_t *)0) {
        if (name_token->next != (pp_expand_node_t *)0 ||
            name_token->token.kind != CTOOL_C_PP_TOKEN_STRING ||
            name_token->token.spelling.size < 2u || name_token->token.spelling.data[0] != '"' ||
            name_token->token.spelling.data[name_token->token.spelling.size - 1u] != '"') {
            status = pp_line_error(context, marker,
                                   "CupidC #line requires one ordinary narrow source-name string");
        } else {
            have_name = CTOOL_TRUE;
            status = pp_line_decode_name(context, marker, &name_token->token, &name_size);
        }
    }
    context->expansion_node_count = saved_expansion_node_count;
    rewound = ctool_arena_rewind(arena, mark);
    if (rewound != CTOOL_OK) {
        if (status == CTOOL_OK) {
            pp_fail(context, rewound, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                    marker->location.column, "CupidC #line expansion scratch could not be rewound");
        }
        return rewound;
    }
    if (status != CTOOL_OK) {
        return status;
    }
    presumed_name = context->location_frame->presumed_name;
    if (have_name == CTOOL_TRUE) {
        status = pp_intern_presumed_name(context, marker, name_size, &presumed_name);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    context->location_frame->presumed_name = presumed_name;
    context->location_frame->physical_anchor = marker->following_physical_line;
    context->location_frame->presumed_anchor = number;
    context->path = presumed_name;
    return CTOOL_OK;
}

static ctool_status_t pp_process_tokens(pp_context_t *context, const pp_token_t *tokens,
                                        ctool_u32 token_count) {
    pp_conditional_t *conditional_stack = (pp_conditional_t *)0;
    ctool_u32 conditional_depth = 0u;
    ctool_bool active = CTOOL_TRUE;
    ctool_u32 index = 0u;
    ctool_status_t status;
    while (index < token_count) {
        if (pp_token_is_directive_marker(&tokens[index]) == CTOOL_FALSE) {
            if (active == CTOOL_TRUE) {
                ctool_u32 range_end = index + 1u;
                while (range_end < token_count &&
                       pp_token_is_directive_marker(&tokens[range_end]) == CTOOL_FALSE) {
                    range_end++;
                }
                status = pp_emit_expanded_range(context, tokens + index, range_end - index);
                if (status != CTOOL_OK) {
                    return status;
                }
                index = range_end;
            } else {
                index++;
            }
            continue;
        }
        {
            pp_token_t marker_storage;
            pp_token_t name_storage;
            const pp_token_t *marker;
            ctool_u32 name_index = index + 1u;
            ctool_u32 end = pp_directive_end(tokens, token_count, name_index);
            const pp_token_t *name;
            ctool_u32 arguments;
            ctool_bool condition;
            status = pp_presume_token(context, &tokens[index], &marker_storage);
            if (status != CTOOL_OK) {
                return status;
            }
            marker = &marker_storage;
            if (name_index == end) {
                index = end;
                continue;
            }
            status = pp_presume_token(context, &tokens[name_index], &name_storage);
            if (status != CTOOL_OK) {
                return status;
            }
            name = &name_storage;
            arguments = name_index + 1u;
            if (pp_token_is_identifier(name) == CTOOL_FALSE) {
                if (active == CTOOL_FALSE) {
                    index = end;
                    continue;
                }
                if (name->kind == CTOOL_C_PP_TOKEN_NUMBER) {
                    pp_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PP_DIAG_LINE,
                            marker->location.line, marker->location.column,
                            "CupidC GNU digit-led line markers are not implemented");
                    return CTOOL_ERR_UNSUPPORTED;
                }
                return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_DIRECTIVE,
                                          "CupidC directive name is invalid");
            }
            if (pp_token_equal_literal(name, "ifdef") == CTOOL_TRUE ||
                pp_token_equal_literal(name, "ifndef") == CTOOL_TRUE ||
                pp_token_equal_literal(name, "if") == CTOOL_TRUE) {
                if (conditional_depth == PP_CONDITIONAL_DEPTH_LIMIT) {
                    pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_CONDITIONAL,
                            marker->location.line, marker->location.column,
                            "CupidC conditional nesting limit exceeded");
                    return CTOOL_ERR_LIMIT;
                }
                if (active == CTOOL_FALSE) {
                    condition = CTOOL_FALSE;
                    status = CTOOL_OK;
                } else if (pp_token_equal_literal(name, "if") == CTOOL_TRUE) {
                    status =
                        pp_evaluate_condition(context, marker, tokens, arguments, end, &condition);
                } else {
                    status = pp_condition_name(context, marker, tokens, arguments, end,
                                               pp_token_equal_literal(name, "ifndef"), &condition);
                }
                if (status != CTOOL_OK) {
                    return status;
                }
                {
                    pp_conditional_t *conditional;
                    status = ctool_arena_alloc_zero(
                        ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*conditional),
                        (ctool_u32)sizeof(void *), (void **)&conditional);
                    if (status != CTOOL_OK) {
                        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, marker->location.line,
                                marker->location.column,
                                "CupidC conditional storage limit exceeded");
                        return status;
                    }
                    conditional->parent_active = active;
                    conditional->current_active =
                        active == CTOOL_TRUE && condition == CTOOL_TRUE ? CTOOL_TRUE : CTOOL_FALSE;
                    conditional->branch_taken = condition;
                    conditional->saw_else = CTOOL_FALSE;
                    conditional->opening_location = marker->location;
                    conditional->previous = conditional_stack;
                    conditional_stack = conditional;
                    active = conditional->current_active;
                }
                conditional_depth++;
            } else if (pp_token_equal_literal(name, "elif") == CTOOL_TRUE) {
                if (conditional_depth == 0u) {
                    return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                              "CupidC #elif has no matching #if");
                }
                if (conditional_stack->saw_else == CTOOL_TRUE) {
                    return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                              "CupidC #elif follows #else");
                }
                if (conditional_stack->parent_active == CTOOL_FALSE ||
                    conditional_stack->branch_taken == CTOOL_TRUE) {
                    condition = CTOOL_FALSE;
                    status = CTOOL_OK;
                } else {
                    status =
                        pp_evaluate_condition(context, marker, tokens, arguments, end, &condition);
                }
                if (status != CTOOL_OK) {
                    return status;
                }
                conditional_stack->current_active =
                    conditional_stack->parent_active == CTOOL_TRUE &&
                            conditional_stack->branch_taken == CTOOL_FALSE &&
                            condition == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
                if (condition == CTOOL_TRUE) {
                    conditional_stack->branch_taken = CTOOL_TRUE;
                }
                active = conditional_stack->current_active;
            } else if (pp_token_equal_literal(name, "else") == CTOOL_TRUE) {
                if (conditional_depth == 0u || arguments != end) {
                    return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                              "CupidC #else is unmatched or malformed");
                }
                if (conditional_stack->saw_else == CTOOL_TRUE) {
                    return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                              "CupidC conditional has multiple #else branches");
                }
                conditional_stack->saw_else = CTOOL_TRUE;
                conditional_stack->current_active =
                    conditional_stack->parent_active == CTOOL_TRUE &&
                            conditional_stack->branch_taken == CTOOL_FALSE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
                conditional_stack->branch_taken = CTOOL_TRUE;
                active = conditional_stack->current_active;
            } else if (pp_token_equal_literal(name, "endif") == CTOOL_TRUE) {
                if (conditional_depth == 0u || arguments != end) {
                    return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_CONDITIONAL,
                                              "CupidC #endif is unmatched or malformed");
                }
                conditional_depth--;
                conditional_stack = conditional_stack->previous;
                active = conditional_stack == (pp_conditional_t *)0
                             ? CTOOL_TRUE
                             : conditional_stack->current_active;
            } else if (active == CTOOL_FALSE) {
                /* Non-conditional directives in skipped groups have no effect. */
            } else if (pp_token_equal_literal(name, "define") == CTOOL_TRUE) {
                status = pp_handle_define(context, marker, tokens, arguments, end);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (pp_token_equal_literal(name, "undef") == CTOOL_TRUE) {
                status = pp_handle_undef(context, marker, tokens, arguments, end);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (pp_token_equal_literal(name, "include") == CTOOL_TRUE) {
                status = pp_handle_include(context, marker, tokens, arguments, end);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (pp_token_equal_literal(name, "line") == CTOOL_TRUE) {
                status = pp_handle_line(context, marker, tokens, arguments, end);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (pp_token_equal_literal(name, "pragma") == CTOOL_TRUE) {
                status = pp_handle_pragma(context, marker, tokens, arguments, end);
                if (status != CTOOL_OK) {
                    return status;
                }
            } else if (pp_token_equal_literal(name, "exe") == CTOOL_TRUE) {
                ctool_u32 exe_end = end;
                /* Keep the raw opener on this logical directive line, but expand the
                 * ordinary suffix as one range so a macro call may cross newlines. */
                while (exe_end < token_count &&
                       pp_token_is_directive_marker(&tokens[exe_end]) == CTOOL_FALSE) {
                    exe_end++;
                }
                status =
                    pp_handle_cupid_exe(context, marker, name, tokens, arguments, end, exe_end);
                if (status != CTOOL_OK) {
                    return status;
                }
                end = exe_end;
            } else if (pp_token_equal_literal(name, "error") == CTOOL_TRUE) {
                return pp_directive_error(context, marker, CTOOL_C_PP_DIAG_ERROR_DIRECTIVE,
                                          "CupidC source reached an active #error");
            } else {
                pp_fail(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_PP_DIAG_DIRECTIVE,
                        marker->location.line, marker->location.column,
                        "CupidC preprocessing directive is not implemented yet");
                return CTOOL_ERR_UNSUPPORTED;
            }
            index = end;
        }
    }
    if (conditional_depth != 0u) {
        pp_fail_at_location(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_CONDITIONAL,
                            conditional_stack->opening_location,
                            "CupidC source ends inside a conditional group");
        return CTOOL_ERR_INPUT;
    }
    return CTOOL_OK;
}

ctool_status_t pp_process_source(pp_context_t *context, const ctool_source_t *source) {
    const ctool_source_t *previous_source = context->source;
    ctool_string_t previous_path = context->path;
    pp_source_cache_t *previous_entry = context->source_entry;
    pp_location_frame_t *previous_location_frame = context->location_frame;
    pp_source_cache_t *entry = pp_source_cache_find(context, &source->path);
    pp_location_frame_t location_frame;
    pp_input_t input;
    ctool_status_t status;
    if (entry == (pp_source_cache_t *)0) {
        status = pp_source_cache_add(context, source, &entry);
        if (status != CTOOL_OK) {
            return status;
        }
    }
    if (entry->pragma_once == CTOOL_TRUE && entry->entered == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    entry->entered = CTOOL_TRUE;
    location_frame.presumed_name = entry->source.path.text;
    location_frame.physical_anchor = 1u;
    location_frame.presumed_anchor = 1u;
    location_frame.previous = previous_location_frame;
    context->source = &entry->source;
    context->path = entry->source.path.text;
    context->source_entry = entry;
    context->location_frame = &location_frame;
    status = CTOOL_OK;
    if (entry->tokenized == CTOOL_FALSE) {
        input.text = (char *)0;
        input.size = 0u;
        input.splice_offsets = (ctool_u32 *)0;
        input.splice_count = 0u;
        status = pp_normalize(context, &input);
        if (status == CTOOL_OK) {
            status = pp_tokenize(context, &input, &entry->tokens, &entry->token_count);
        }
        if (status == CTOOL_OK) {
            entry->tokenized = CTOOL_TRUE;
        }
    }
    if (status == CTOOL_OK) {
        status = pp_process_tokens(context, entry->tokens, entry->token_count);
    }
    context->source = previous_source;
    context->path = previous_path;
    context->source_entry = previous_entry;
    context->location_frame = previous_location_frame;
    return status;
}

ctool_status_t pp_install_macro_actions(pp_context_t *context) {
    ctool_u32 index;
    for (index = 0u; index < context->request->macro_action_count; index++) {
        const ctool_c_pp_macro_action_t *action = &context->request->macro_actions[index];
        ctool_status_t status;
        if (action->kind == CTOOL_C_PP_MACRO_UNDEF) {
            status = pp_undefine_macro(context, action->name, 0u, 0u);
        } else {
            ctool_source_t replacement_source;
            pp_input_t input;
            pp_token_t *replacement;
            ctool_u32 replacement_count;
            const ctool_source_t *previous_source = context->source;
            ctool_string_t previous_path = context->path;
            replacement_source.path.text = context->path;
            replacement_source.contents =
                ctool_bytes(action->replacement.data, action->replacement.size);
            context->source = &replacement_source;
            input.text = (char *)0;
            input.size = 0u;
            input.splice_offsets = (ctool_u32 *)0;
            input.splice_count = 0u;
            status = pp_normalize(context, &input);
            if (status == CTOOL_OK) {
                status = pp_tokenize(context, &input, &replacement, &replacement_count);
            }
            context->source = previous_source;
            context->path = previous_path;
            if (status == CTOOL_OK) {
                status = pp_define_object_macro(context, action->name, replacement,
                                                replacement_count, 0u, 0u);
            }
        }
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}

ctool_status_t pp_process_forced_includes(pp_context_t *context) {
    ctool_u32 index;
    for (index = 0u; index < context->request->forced_include_count; index++) {
        ctool_source_t source;
        pp_source_cache_t *cached =
            pp_source_cache_find(context, &context->request->forced_includes[index]);
        ctool_status_t status;
        if (cached != (pp_source_cache_t *)0) {
            source = cached->source;
            status = CTOOL_OK;
        } else {
            status = ctool_job_load_source(context->job, &context->request->forced_includes[index],
                                           &source);
        }
        if (status != CTOOL_OK) {
            ctool_string_t previous_path = context->path;
            ctool_u32 code = status == CTOOL_ERR_NOT_FOUND ? CTOOL_C_PP_DIAG_INCLUDE_NOT_FOUND
                                                           : pp_include_diagnostic_code(status);
            context->path = context->request->forced_includes[index].text;
            pp_fail(context, status, code, 0u, 0u,
                    status == CTOOL_ERR_NOT_FOUND
                        ? "CupidC forced include file was not found"
                        : "CupidC forced include file could not be loaded");
            context->path = previous_path;
            return status;
        }
        if (context->include_depth == PP_INCLUDE_DEPTH_LIMIT) {
            pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_INCLUDE_DEPTH, 0u, 0u,
                    "CupidC forced include depth limit exceeded");
            return CTOOL_ERR_LIMIT;
        }
        context->include_depth++;
        status = pp_process_source(context, &source);
        context->include_depth--;
        if (status != CTOOL_OK) {
            return status;
        }
    }
    return CTOOL_OK;
}
