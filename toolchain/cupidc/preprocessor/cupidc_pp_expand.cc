/**
 * @file cupidc_pp_expand.cc
 * @brief Expand CupidC macros.
 *
 * Rescans replacements with hide sets, expands arguments, and handles
 * stringification, token pastes, and predefined macros.
 */

#include "cupidc_pp_internal.h"

typedef struct {
    pp_expand_node_t *raw;
    ctool_u32 raw_count;
    pp_expand_list_t expanded;
    ctool_bool omitted;
} pp_macro_argument_t;

static ctool_bool pp_hide_contains(const pp_hide_t *hide, const pp_macro_t *macro) {
    while (hide != (const pp_hide_t *)0) {
        if (hide->macro == macro) {
            return CTOOL_TRUE;
        }
        hide = hide->next;
    }
    return CTOOL_FALSE;
}

static ctool_status_t pp_hide_add(pp_context_t *context, const pp_hide_t *hide, pp_macro_t *macro,
                                  const pp_token_t *location, const pp_hide_t **result_out) {
    pp_hide_t *entry;
    ctool_status_t status;
    if (pp_hide_contains(hide, macro) == CTOOL_TRUE) {
        *result_out = hide;
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*entry),
                                    (ctool_u32)sizeof(void *), (void **)&entry);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, location->location.line,
                location->location.column, "CupidC macro hide-set storage limit exceeded");
        return status;
    }
    entry->macro = macro;
    entry->next = hide;
    *result_out = entry;
    return CTOOL_OK;
}

static ctool_status_t pp_hide_union(pp_context_t *context, const pp_hide_t *left,
                                    const pp_hide_t *right, const pp_token_t *location,
                                    const pp_hide_t **result_out) {
    ctool_status_t status;
    *result_out = left;
    while (right != (const pp_hide_t *)0) {
        status = pp_hide_add(context, *result_out, right->macro, location, result_out);
        if (status != CTOOL_OK) {
            return status;
        }
        right = right->next;
    }
    return CTOOL_OK;
}

static ctool_status_t pp_hide_intersection(pp_context_t *context, const pp_hide_t *left,
                                           const pp_hide_t *right, const pp_token_t *location,
                                           const pp_hide_t **result_out) {
    ctool_status_t status;
    *result_out = (const pp_hide_t *)0;
    while (left != (const pp_hide_t *)0) {
        if (pp_hide_contains(right, left->macro) == CTOOL_TRUE) {
            status = pp_hide_add(context, *result_out, left->macro, location, result_out);
            if (status != CTOOL_OK) {
                return status;
            }
        }
        left = left->next;
    }
    return CTOOL_OK;
}

void pp_expand_list_zero(pp_expand_list_t *list) {
    list->head = (pp_expand_node_t *)0;
    list->tail = (pp_expand_node_t *)0;
    list->count = 0u;
    list->trailing_space = CTOOL_FALSE;
}

static ctool_status_t pp_expand_node_new(pp_context_t *context, const pp_token_t *token,
                                         const pp_hide_t *hide, pp_expand_node_t **node_out) {
    pp_expand_node_t *node;
    ctool_status_t status;
    if (context->expansion_node_count == PP_TOKEN_LIMIT) {
        pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_MACRO_EXPANSION, token->location.line,
                token->location.column, "CupidC macro expansion token limit exceeded");
        return CTOOL_ERR_LIMIT;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*node),
                                    (ctool_u32)sizeof(void *), (void **)&node);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, token->location.line,
                token->location.column, "CupidC macro expansion storage limit exceeded");
        return status;
    }
    node->token = *token;
    node->kind = PP_EXPAND_TOKEN;
    node->hide = hide;
    context->expansion_node_count++;
    *node_out = node;
    return CTOOL_OK;
}

static void pp_expand_list_append_node(pp_expand_list_t *list, pp_expand_node_t *node) {
    node->next = (pp_expand_node_t *)0;
    if (list->tail == (pp_expand_node_t *)0) {
        list->head = node;
    } else {
        list->tail->next = node;
    }
    list->tail = node;
    list->count++;
}

ctool_status_t pp_expand_list_append_copy(pp_context_t *context, pp_expand_list_t *list,
                                                 const pp_token_t *token, const pp_hide_t *hide) {
    pp_expand_node_t *node;
    ctool_status_t status = pp_expand_node_new(context, token, hide, &node);
    if (status == CTOOL_OK) {
        pp_expand_list_append_node(list, node);
    }
    return status;
}

static ctool_status_t pp_expand_list_append_special(pp_context_t *context, pp_expand_list_t *list,
                                                    pp_expand_kind_t kind, const pp_token_t *token,
                                                    const pp_hide_t *hide) {
    pp_expand_node_t *node;
    ctool_status_t status = pp_expand_node_new(context, token, hide, &node);
    if (status == CTOOL_OK) {
        node->kind = kind;
        pp_expand_list_append_node(list, node);
    }
    return status;
}

static ctool_status_t pp_expand_list_copy_range(pp_context_t *context, pp_expand_node_t *node,
                                                ctool_u32 count, pp_expand_list_t *copy_out) {
    ctool_u32 index;
    ctool_status_t status;
    pp_expand_list_zero(copy_out);
    for (index = 0u; index < count; index++) {
        if (node == (pp_expand_node_t *)0) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION, 0u, 0u,
                    "CupidC macro argument range became inconsistent");
            return CTOOL_ERR_INTERNAL;
        }
        status = pp_expand_list_append_copy(context, copy_out, &node->token, node->hide);
        if (status != CTOOL_OK) {
            return status;
        }
        copy_out->tail->condition_defined = node->condition_defined;
        node = node->next;
    }
    return CTOOL_OK;
}

static pp_expand_node_t *pp_expand_list_pop(pp_expand_list_t *list) {
    pp_expand_node_t *node = list->head;
    if (node == (pp_expand_node_t *)0) {
        return node;
    }
    list->head = node->next;
    if (list->head == (pp_expand_node_t *)0) {
        list->tail = (pp_expand_node_t *)0;
    }
    node->next = (pp_expand_node_t *)0;
    list->count--;
    return node;
}

static void pp_expand_list_prepend(pp_expand_list_t *list, pp_expand_list_t *prefix) {
    if (prefix->head == (pp_expand_node_t *)0) {
        return;
    }
    prefix->tail->next = list->head;
    if (list->tail == (pp_expand_node_t *)0) {
        list->tail = prefix->tail;
    }
    list->head = prefix->head;
    list->count += prefix->count;
    pp_expand_list_zero(prefix);
}

static ctool_status_t pp_collect_macro_arguments(pp_context_t *context, pp_macro_t *macro,
                                                 pp_expand_node_t *name,
                                                 pp_expand_node_t **close_out,
                                                 pp_macro_argument_t **arguments_out,
                                                 ctool_u32 *argument_count_out) {
    pp_expand_node_t *open = name->next;
    pp_expand_node_t *cursor;
    pp_expand_node_t *argument_start;
    pp_expand_node_t *close = (pp_expand_node_t *)0;
    pp_macro_argument_t *arguments = (pp_macro_argument_t *)0;
    ctool_u32 depth = 0u;
    ctool_u32 separators = 0u;
    ctool_u32 syntactic_argument_count;
    ctool_u32 argument_count = macro->parameter_count + (macro->variadic == CTOOL_TRUE ? 1u : 0u);
    ctool_u32 argument_index = 0u;
    ctool_u32 token_count = 0u;
    ctool_status_t status;

    if (open == (pp_expand_node_t *)0 || pp_token_equal_literal(&open->token, "(") == CTOOL_FALSE) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_ARGUMENTS,
                name->token.location.line, name->token.location.column,
                "CupidC function macro opening delimiter is missing");
        return CTOOL_ERR_INTERNAL;
    }
    cursor = open->next;
    while (cursor != (pp_expand_node_t *)0) {
        if (pp_token_equal_literal(&cursor->token, "(") == CTOOL_TRUE) {
            depth++;
        } else if (pp_token_equal_literal(&cursor->token, ")") == CTOOL_TRUE) {
            if (depth == 0u) {
                close = cursor;
                break;
            }
            depth--;
        } else if (depth == 0u && pp_token_equal_literal(&cursor->token, ",") == CTOOL_TRUE) {
            separators++;
        }
        cursor = cursor->next;
    }
    if (close == (pp_expand_node_t *)0) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_ARGUMENTS,
                name->token.location.line, name->token.location.column,
                "CupidC function macro invocation is unterminated");
        return CTOOL_ERR_INPUT;
    }
    if (open->next == close && macro->parameter_count == 0u &&
        (macro->variadic == CTOOL_FALSE || context->request->gnu_extensions == CTOOL_TRUE)) {
        syntactic_argument_count = 0u;
    } else {
        syntactic_argument_count = separators + 1u;
    }
    if ((macro->variadic == CTOOL_FALSE && syntactic_argument_count != macro->parameter_count) ||
        (macro->variadic == CTOOL_TRUE && syntactic_argument_count < macro->parameter_count) ||
        (macro->variadic == CTOOL_TRUE && syntactic_argument_count == macro->parameter_count &&
         context->request->gnu_extensions == CTOOL_FALSE)) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_ARGUMENTS,
                name->token.location.line, name->token.location.column,
                "CupidC function macro argument count differs");
        return CTOOL_ERR_INPUT;
    }
    if (argument_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), argument_count,
                                        (ctool_u32)sizeof(*arguments), (ctool_u32)sizeof(void *),
                                        (void **)&arguments);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, name->token.location.line,
                    name->token.location.column, "CupidC macro argument storage limit exceeded");
            return status;
        }
        if (arguments == (pp_macro_argument_t *)0) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                    name->token.location.line, name->token.location.column,
                    "CupidC macro argument storage was not returned");
            return CTOOL_ERR_INTERNAL;
        }
    } else {
        *close_out = close;
        *arguments_out = (pp_macro_argument_t *)0;
        *argument_count_out = 0u;
        return CTOOL_OK;
    }

    argument_start = open->next;
    depth = 0u;
    cursor = open->next;
    while (cursor != close) {
        ctool_bool separator =
            depth == 0u && pp_token_equal_literal(&cursor->token, ",") == CTOOL_TRUE &&
                    (macro->variadic == CTOOL_FALSE || argument_index < macro->parameter_count)
                ? CTOOL_TRUE
                : CTOOL_FALSE;
        if (separator == CTOOL_TRUE) {
            arguments[argument_index].raw = argument_start;
            arguments[argument_index].raw_count = token_count;
            pp_expand_list_zero(&arguments[argument_index].expanded);
            arguments[argument_index].omitted = CTOOL_FALSE;
            argument_index++;
            argument_start = cursor->next;
            token_count = 0u;
        } else {
            if (pp_token_equal_literal(&cursor->token, "(") == CTOOL_TRUE) {
                depth++;
            } else if (pp_token_equal_literal(&cursor->token, ")") == CTOOL_TRUE) {
                depth--;
            }
            token_count++;
        }
        cursor = cursor->next;
    }
    if (syntactic_argument_count != 0u) {
        arguments[argument_index].raw = argument_start;
        arguments[argument_index].raw_count = token_count;
        pp_expand_list_zero(&arguments[argument_index].expanded);
        arguments[argument_index].omitted = CTOOL_FALSE;
    }
    if (macro->variadic == CTOOL_TRUE && syntactic_argument_count == macro->parameter_count) {
        arguments[macro->parameter_count].raw = close;
        arguments[macro->parameter_count].raw_count = 0u;
        pp_expand_list_zero(&arguments[macro->parameter_count].expanded);
        arguments[macro->parameter_count].omitted = CTOOL_TRUE;
    }
    *close_out = close;
    *arguments_out = arguments;
    *argument_count_out = argument_count;
    return CTOOL_OK;
}

static ctool_status_t pp_expand_macro_arguments(pp_context_t *context, pp_macro_t *macro,
                                                pp_macro_argument_t *arguments,
                                                ctool_u32 argument_count,
                                                const pp_token_t *invocation) {
    ctool_u32 index;
    ctool_status_t status;
    if (context->expansion_depth == PP_MACRO_EXPANSION_DEPTH_LIMIT) {
        pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                invocation->location.line, invocation->location.column,
                "CupidC macro expansion depth limit exceeded");
        return CTOOL_ERR_LIMIT;
    }
    context->expansion_depth++;
    for (index = 0u; index < argument_count; index++) {
        pp_expand_list_t argument_work;
        if (macro->parameter_expanded[index] == CTOOL_FALSE) {
            continue;
        }
        status = pp_expand_list_copy_range(context, arguments[index].raw,
                                           arguments[index].raw_count, &argument_work);
        if (status == CTOOL_OK) {
            status = pp_expand_work(context, &argument_work, &arguments[index].expanded);
        }
        if (status != CTOOL_OK) {
            context->expansion_depth--;
            return status;
        }
    }
    context->expansion_depth--;
    return CTOOL_OK;
}

static pp_token_t pp_replacement_token(const pp_token_t *source, const pp_token_t *invocation) {
    pp_token_t token = *source;
    token.location = invocation->location;
    token.physical_location = invocation->physical_location;
    token.pack_alignment = invocation->pack_alignment;
    token.following_physical_line = 0u;
    token.at_line_start = CTOOL_FALSE;
    token.header_name = CTOOL_FALSE;
    token.location_presumed = CTOOL_TRUE;
    return token;
}

static ctool_status_t pp_generated_token(pp_context_t *context, const pp_token_t *source,
                                         ctool_c_pp_token_kind_t kind, ctool_string_t spelling,
                                         pp_token_t *token_out) {
    ctool_status_t status;
    *token_out = *source;
    token_out->kind = kind;
    status = ctool_arena_copy_string(ctool_job_arena(context->job), spelling, &token_out->spelling);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, source->location.line,
                source->location.column, "CupidC generated token storage limit exceeded");
    }
    return status;
}

static ctool_u32 pp_decimal_u32(char *output, ctool_u32 value) {
    char reverse[10];
    ctool_u32 count = 0u;
    ctool_u32 index;
    do {
        reverse[count] = (char)('0' + (char)(value % 10u));
        count++;
        value /= 10u;
    } while (value != 0u);
    for (index = 0u; index < count; index++) {
        output[index] = reverse[count - index - 1u];
    }
    return count;
}

static ctool_status_t pp_predefined_file_token(pp_context_t *context, const pp_token_t *source,
                                               pp_token_t *token_out) {
    ctool_string_t path = source->location.path;
    ctool_u32 size = 2u;
    ctool_u32 index;
    ctool_u32 offset = 0u;
    char *spelling;
    ctool_status_t status;
    for (index = 0u; index < path.size; index++) {
        ctool_u8 value = (ctool_u8)path.data[index];
        ctool_u32 width = value == (ctool_u8)'\\' || value == (ctool_u8)'"' ? 2u
                          : value < 0x20u || value >= 0x7fu                 ? 4u
                                                                            : 1u;
        if (size > 0xffffffffu - width) {
            pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, source->location.line,
                    source->location.column, "CupidC __FILE__ spelling is too large");
            return CTOOL_ERR_OVERFLOW;
        }
        size += width;
    }
    if (size == 0xffffffffu) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, source->location.line,
                source->location.column, "CupidC __FILE__ spelling is too large");
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), size + 1u, 1u, 1u,
                                    (void **)&spelling);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, source->location.line,
                source->location.column, "CupidC __FILE__ token storage limit exceeded");
        return status;
    }
    spelling[offset++] = '"';
    for (index = 0u; index < path.size; index++) {
        ctool_u8 value = (ctool_u8)path.data[index];
        if (value == (ctool_u8)'\\' || value == (ctool_u8)'"') {
            spelling[offset++] = '\\';
            spelling[offset++] = (char)value;
        } else if (value < 0x20u || value >= 0x7fu) {
            spelling[offset++] = '\\';
            spelling[offset++] = (char)('0' + (char)((value >> 6u) & 7u));
            spelling[offset++] = (char)('0' + (char)((value >> 3u) & 7u));
            spelling[offset++] = (char)('0' + (char)(value & 7u));
        } else {
            spelling[offset++] = (char)value;
        }
    }
    spelling[offset++] = '"';
    *token_out = *source;
    token_out->kind = CTOOL_C_PP_TOKEN_STRING;
    token_out->spelling.data = spelling;
    token_out->spelling.size = size;
    return CTOOL_OK;
}

static ctool_status_t pp_predefined_quoted_token(pp_context_t *context, const pp_token_t *source,
                                                 ctool_string_t value, pp_token_t *token_out) {
    char *spelling;
    ctool_u32 index;
    ctool_status_t status = ctool_arena_alloc_zero(ctool_job_arena(context->job), value.size + 3u,
                                                   1u, 1u, (void **)&spelling);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, source->location.line,
                source->location.column, "CupidC predefined string token storage limit exceeded");
        return status;
    }
    spelling[0] = '"';
    for (index = 0u; index < value.size; index++) {
        spelling[index + 1u] = value.data[index];
    }
    spelling[value.size + 1u] = '"';
    *token_out = *source;
    token_out->kind = CTOOL_C_PP_TOKEN_STRING;
    token_out->spelling.data = spelling;
    token_out->spelling.size = value.size + 2u;
    return CTOOL_OK;
}

static ctool_status_t pp_build_predefined_replacement(pp_context_t *context,
                                                      const pp_token_t *source,
                                                      pp_expand_list_t *replacement_out) {
    static const char one[] = "1";
    static const char zero[] = "0";
    static const char two[] = "2";
    static const char three[] = "3";
    static const char four[] = "4";
    static const char five[] = "5";
    static const char c11[] = "201112L";
    static const char default_date[] = "Jan  1 1970";
    static const char default_time[] = "00:00:00";
    char line[10];
    ctool_string_t spelling;
    pp_token_t token;
    ctool_status_t status;
    pp_expand_list_zero(replacement_out);
    if (pp_token_equal_literal(source, "__FILE__") == CTOOL_TRUE) {
        status = pp_predefined_file_token(context, source, &token);
    } else if (pp_token_equal_literal(source, "__LINE__") == CTOOL_TRUE) {
        spelling.data = line;
        spelling.size = pp_decimal_u32(line, source->location.line);
        status = pp_generated_token(context, source, CTOOL_C_PP_TOKEN_NUMBER, spelling, &token);
    } else if (pp_token_equal_literal(source, "__DATE__") == CTOOL_TRUE ||
               pp_token_equal_literal(source, "__TIME__") == CTOOL_TRUE) {
        ctool_string_t value = pp_token_equal_literal(source, "__DATE__") == CTOOL_TRUE
                                   ? context->request->translation_date
                                   : context->request->translation_time;
        if (value.size == 0u) {
            if (pp_token_equal_literal(source, "__DATE__") == CTOOL_TRUE) {
                value.data = default_date;
                value.size = (ctool_u32)(sizeof(default_date) - 1u);
            } else {
                value.data = default_time;
                value.size = (ctool_u32)(sizeof(default_time) - 1u);
            }
        }
        status = pp_predefined_quoted_token(context, source, value, &token);
    } else {
        if (pp_token_equal_literal(source, "__STDC_HOSTED__") == CTOOL_TRUE &&
            context->request->hosted_environment == CTOOL_FALSE) {
            spelling.data = zero;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_RELAXED") == CTOOL_TRUE) {
            spelling.data = zero;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_CONSUME") == CTOOL_TRUE) {
            spelling.data = one;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_ACQUIRE") == CTOOL_TRUE) {
            spelling.data = two;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_RELEASE") == CTOOL_TRUE) {
            spelling.data = three;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_ACQ_REL") == CTOOL_TRUE) {
            spelling.data = four;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__ATOMIC_SEQ_CST") == CTOOL_TRUE) {
            spelling.data = five;
            spelling.size = 1u;
        } else if (pp_token_equal_literal(source, "__STDC_VERSION__") == CTOOL_TRUE) {
            spelling.data = c11;
            spelling.size = 7u;
        } else {
            spelling.data = one;
            spelling.size = 1u;
        }
        status = pp_generated_token(context, source, CTOOL_C_PP_TOKEN_NUMBER, spelling, &token);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return pp_expand_list_append_copy(context, replacement_out, &token, (const pp_hide_t *)0);
}

static ctool_status_t
pp_append_argument_replacement(pp_context_t *context, const pp_macro_argument_t *argument,
                               ctool_bool expanded, ctool_bool placemarker_if_empty,
                               const pp_token_t *placeholder, const pp_token_t *invocation,
                               const pp_hide_t *base_hide, pp_expand_list_t *replacement_out) {
    pp_expand_node_t *node;
    ctool_u32 count;
    ctool_u32 index;
    ctool_status_t status;
    if (argument == (const pp_macro_argument_t *)0) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                invocation->location.line, invocation->location.column,
                "CupidC macro argument replacement is missing");
        return CTOOL_ERR_INTERNAL;
    }
    node = expanded == CTOOL_TRUE ? argument->expanded.head : argument->raw;
    count = expanded == CTOOL_TRUE ? argument->expanded.count : argument->raw_count;
    if (count == 0u && placemarker_if_empty == CTOOL_TRUE) {
        pp_token_t marker = pp_replacement_token(placeholder, invocation);
        return pp_expand_list_append_special(context, replacement_out, PP_EXPAND_PLACEMARKER,
                                             &marker, base_hide);
    }
    for (index = 0u; index < count; index++) {
        pp_token_t token;
        const pp_hide_t *hide;
        if (node == (pp_expand_node_t *)0) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                    invocation->location.line, invocation->location.column,
                    "CupidC macro argument replacement became inconsistent");
            return CTOOL_ERR_INTERNAL;
        }
        token = node->token;
        status = pp_hide_union(context, node->hide, base_hide, invocation, &hide);
        if (status != CTOOL_OK) {
            return status;
        }
        if (index == 0u) {
            token.leading_space = placeholder->leading_space;
        }
        token.pack_alignment = invocation->pack_alignment;
        token.at_line_start = CTOOL_FALSE;
        token.header_name = CTOOL_FALSE;
        status = pp_expand_list_append_copy(context, replacement_out, &token, hide);
        if (status != CTOOL_OK) {
            return status;
        }
        replacement_out->tail->condition_defined = CTOOL_FALSE;
        node = node->next;
    }
    return CTOOL_OK;
}

static ctool_status_t
pp_stringify_argument(pp_context_t *context, const pp_macro_argument_t *argument,
                      const pp_token_t *operator_token, const pp_token_t *invocation,
                      const pp_hide_t *base_hide, pp_expand_list_t *replacement_out) {
    pp_expand_node_t *node = argument->raw;
    ctool_u32 size = 2u;
    ctool_u32 index;
    ctool_u32 offset = 0u;
    char *spelling;
    pp_token_t token;
    ctool_status_t status;
    for (index = 0u; index < argument->raw_count; index++) {
        ctool_u32 character;
        if (node == (pp_expand_node_t *)0) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                    invocation->location.line, invocation->location.column,
                    "CupidC stringification argument became inconsistent");
            return CTOOL_ERR_INTERNAL;
        }
        if (index != 0u && node->token.leading_space == CTOOL_TRUE) {
            if (size == 0xffffffffu) {
                pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT,
                        invocation->location.line, invocation->location.column,
                        "CupidC stringified macro argument is too large");
                return CTOOL_ERR_OVERFLOW;
            }
            size++;
        }
        for (character = 0u; character < node->token.spelling.size; character++) {
            ctool_u32 addition = (node->token.kind == CTOOL_C_PP_TOKEN_STRING ||
                                  node->token.kind == CTOOL_C_PP_TOKEN_CHARACTER) &&
                                         (node->token.spelling.data[character] == '\\' ||
                                          node->token.spelling.data[character] == '"')
                                     ? 2u
                                     : 1u;
            if (size > 0xffffffffu - addition) {
                pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT,
                        invocation->location.line, invocation->location.column,
                        "CupidC stringified macro argument is too large");
                return CTOOL_ERR_OVERFLOW;
            }
            size += addition;
        }
        node = node->next;
    }
    if (size == 0xffffffffu) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                invocation->location.column, "CupidC stringified macro argument is too large");
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), size + 1u, 1u, 1u,
                                    (void **)&spelling);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                invocation->location.column, "CupidC stringified macro storage limit exceeded");
        return status;
    }
    spelling[offset] = '"';
    offset++;
    node = argument->raw;
    for (index = 0u; index < argument->raw_count; index++) {
        ctool_u32 character;
        if (index != 0u && node->token.leading_space == CTOOL_TRUE) {
            spelling[offset] = ' ';
            offset++;
        }
        for (character = 0u; character < node->token.spelling.size; character++) {
            char value = node->token.spelling.data[character];
            if ((node->token.kind == CTOOL_C_PP_TOKEN_STRING ||
                 node->token.kind == CTOOL_C_PP_TOKEN_CHARACTER) &&
                (value == '\\' || value == '"')) {
                spelling[offset] = '\\';
                offset++;
            }
            spelling[offset] = value;
            offset++;
        }
        node = node->next;
    }
    spelling[offset] = '"';
    token = pp_replacement_token(operator_token, invocation);
    token.kind = CTOOL_C_PP_TOKEN_STRING;
    token.spelling.data = spelling;
    token.spelling.size = size;
    return pp_expand_list_append_copy(context, replacement_out, &token, base_hide);
}

static ctool_status_t pp_paste_tokens(pp_context_t *context, pp_expand_node_t *left,
                                      const pp_expand_node_t *right, const pp_token_t *invocation) {
    ctool_u32 size;
    char *spelling;
    pp_input_t input;
    pp_token_t *tokens;
    ctool_u32 token_count;
    pp_context_t scratch;
    const pp_hide_t *hide;
    ctool_status_t status;
    if (left->kind == PP_EXPAND_PLACEMARKER && right->kind == PP_EXPAND_PLACEMARKER) {
        left->condition_defined = CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (left->kind == PP_EXPAND_PLACEMARKER) {
        ctool_bool leading_space = left->token.leading_space;
        left->kind = right->kind;
        left->token = right->token;
        left->token.leading_space = leading_space;
        left->hide = right->hide;
        left->condition_defined = CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (right->kind == PP_EXPAND_PLACEMARKER) {
        left->condition_defined = CTOOL_FALSE;
        return CTOOL_OK;
    }
    if (left->kind != PP_EXPAND_TOKEN || right->kind != PP_EXPAND_TOKEN) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_PASTE, invocation->location.line,
                invocation->location.column, "CupidC macro paste operands are invalid");
        return CTOOL_ERR_INPUT;
    }
    if (left->token.spelling.size > 0xffffffffu - right->token.spelling.size) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                invocation->location.column, "CupidC pasted token is too large");
        return CTOOL_ERR_OVERFLOW;
    }
    size = left->token.spelling.size + right->token.spelling.size;
    if (size == 0xffffffffu) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                invocation->location.column, "CupidC pasted token is too large");
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), size + 1u, 1u, 1u,
                                    (void **)&spelling);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                invocation->location.column, "CupidC pasted token storage limit exceeded");
        return status;
    }
    for (token_count = 0u; token_count < left->token.spelling.size; token_count++) {
        spelling[token_count] = left->token.spelling.data[token_count];
    }
    for (token_count = 0u; token_count < right->token.spelling.size; token_count++) {
        spelling[left->token.spelling.size + token_count] = right->token.spelling.data[token_count];
    }
    input.text = spelling;
    input.size = size;
    input.splice_offsets = (ctool_u32 *)0;
    input.splice_count = 0u;
    scratch = *context;
    scratch.failure_status = CTOOL_OK;
    scratch.failure_code = 0u;
    scratch.failure_line = 0u;
    scratch.failure_column = 0u;
    scratch.failure_message = "CupidC pasted-token validation failed";
    status = pp_tokenize(&scratch, &input, &tokens, &token_count);
    if (status != CTOOL_OK || token_count != 1u || tokens[0].spelling.size != size) {
        if (status != CTOOL_OK && status != CTOOL_ERR_INPUT) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, invocation->location.line,
                    invocation->location.column, "CupidC pasted-token validation exceeded a limit");
            return status;
        }
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_PASTE, invocation->location.line,
                invocation->location.column,
                "CupidC macro paste does not form one preprocessing token");
        return CTOOL_ERR_INPUT;
    }
    status = pp_hide_intersection(context, left->hide, right->hide, invocation, &hide);
    if (status != CTOOL_OK) {
        return status;
    }
    tokens[0].location = invocation->location;
    tokens[0].physical_location = invocation->physical_location;
    tokens[0].pack_alignment = invocation->pack_alignment;
    tokens[0].following_physical_line = 0u;
    tokens[0].leading_space = left->token.leading_space;
    tokens[0].at_line_start = CTOOL_FALSE;
    tokens[0].header_name = CTOOL_FALSE;
    tokens[0].location_presumed = CTOOL_TRUE;
    left->token = tokens[0];
    left->hide = hide;
    left->condition_defined = CTOOL_FALSE;
    return CTOOL_OK;
}

static ctool_status_t pp_resolve_pastes(pp_context_t *context, pp_expand_list_t *replacement,
                                        const pp_token_t *invocation) {
    pp_expand_node_t *node = replacement->head;
    pp_expand_node_t *previous = (pp_expand_node_t *)0;
    ctool_status_t status;
    while (node != (pp_expand_node_t *)0) {
        if (node->kind == PP_EXPAND_PASTE) {
            pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_PASTE,
                    invocation->location.line, invocation->location.column,
                    "CupidC macro paste has no left operand");
            return CTOOL_ERR_INPUT;
        }
        if (node->next != (pp_expand_node_t *)0 && node->next->kind == PP_EXPAND_PASTE) {
            pp_expand_node_t *right = node->next->next;
            if (right == (pp_expand_node_t *)0 || right->kind == PP_EXPAND_PASTE) {
                pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_PASTE,
                        invocation->location.line, invocation->location.column,
                        "CupidC macro paste has an invalid operand");
                return CTOOL_ERR_INPUT;
            }
            status = pp_paste_tokens(context, node, right, invocation);
            if (status != CTOOL_OK) {
                return status;
            }
            node->next = right->next;
            replacement->count -= 2u;
            continue;
        }
        previous = node;
        node = node->next;
    }
    replacement->tail = previous;
    previous = (pp_expand_node_t *)0;
    node = replacement->head;
    while (node != (pp_expand_node_t *)0) {
        if (node->kind == PP_EXPAND_PLACEMARKER) {
            if (node->token.leading_space == CTOOL_TRUE) {
                if (node->next != (pp_expand_node_t *)0) {
                    node->next->token.leading_space = CTOOL_TRUE;
                } else {
                    replacement->trailing_space = CTOOL_TRUE;
                }
            }
            if (previous == (pp_expand_node_t *)0) {
                replacement->head = node->next;
            } else {
                previous->next = node->next;
            }
            replacement->count--;
            node = node->next;
            continue;
        }
        previous = node;
        node = node->next;
    }
    replacement->tail = previous;
    return CTOOL_OK;
}

static void pp_apply_pending_space(pp_expand_list_t *replacement, pp_expand_node_t *old_tail,
                                   ctool_bool *pending_space) {
    pp_expand_node_t *first =
        old_tail == (pp_expand_node_t *)0 ? replacement->head : old_tail->next;
    if (first != (pp_expand_node_t *)0 && *pending_space == CTOOL_TRUE) {
        first->token.leading_space = CTOOL_TRUE;
        *pending_space = CTOOL_FALSE;
    }
}

static ctool_status_t pp_build_replacement(pp_context_t *context, pp_macro_t *macro,
                                           pp_expand_node_t *invocation,
                                           pp_macro_argument_t *arguments,
                                           const pp_hide_t *base_hide,
                                           pp_expand_list_t *replacement_out) {
    ctool_u32 index = 0u;
    ctool_bool pending_space = CTOOL_FALSE;
    ctool_status_t status;
    pp_expand_list_zero(replacement_out);
    if (macro->function_like == CTOOL_TRUE && macro->replacement_count != 0u &&
        macro->replacement_parameters == (ctool_u32 *)0) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                invocation->token.location.line, invocation->token.location.column,
                "CupidC function macro substitution plan is missing");
        return CTOOL_ERR_INTERNAL;
    }
    if (macro->function_like == CTOOL_TRUE &&
        (macro->parameter_count != 0u || macro->variadic == CTOOL_TRUE) &&
        arguments == (pp_macro_argument_t *)0) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                invocation->token.location.line, invocation->token.location.column,
                "CupidC function macro arguments are missing");
        return CTOOL_ERR_INTERNAL;
    }
    while (index < macro->replacement_count) {
        pp_expand_node_t *old_tail = replacement_out->tail;
        ctool_u32 old_count = replacement_out->count;
        const pp_token_t *replacement = &macro->replacement[index];
        ctool_u32 parameter = PP_NOT_A_PARAMETER;
        if (macro->function_like == CTOOL_TRUE) {
            parameter = macro->replacement_parameters[index];
        }
        if (context->request->gnu_extensions == CTOOL_TRUE && macro->variadic == CTOOL_TRUE &&
            arguments != (pp_macro_argument_t *)0 && index + 2u < macro->replacement_count &&
            macro->replacement_parameters != (ctool_u32 *)0 &&
            pp_token_equal_literal(replacement, ",") == CTOOL_TRUE &&
            pp_token_is_paste_operator(&macro->replacement[index + 1u]) == CTOOL_TRUE &&
            macro->replacement_parameters[index + 2u] == macro->parameter_count) {
            const pp_macro_argument_t *argument = &arguments[macro->parameter_count];
            if (argument->omitted == CTOOL_FALSE) {
                pp_token_t comma = pp_replacement_token(replacement, &invocation->token);
                pp_token_t variadic_placeholder = macro->replacement[index + 2u];
                variadic_placeholder.leading_space = CTOOL_FALSE;
                status = pp_expand_list_append_copy(context, replacement_out, &comma, base_hide);
                if (status == CTOOL_OK) {
                    status = pp_append_argument_replacement(
                        context, argument, CTOOL_FALSE, CTOOL_FALSE, &variadic_placeholder,
                        &invocation->token, base_hide, replacement_out);
                }
                if (status != CTOOL_OK) {
                    return status;
                }
                pp_apply_pending_space(replacement_out, old_tail, &pending_space);
            }
            index += 3u;
            continue;
        }
        if (macro->function_like == CTOOL_TRUE &&
            pp_token_is_stringify_operator(replacement) == CTOOL_TRUE) {
            if (macro->replacement_parameters == (ctool_u32 *)0 ||
                arguments == (pp_macro_argument_t *)0 || index + 1u >= macro->replacement_count) {
                pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                        invocation->token.location.line, invocation->token.location.column,
                        "CupidC macro stringification plan is invalid");
                return CTOOL_ERR_INTERNAL;
            }
            parameter = macro->replacement_parameters[index + 1u];
            status = pp_stringify_argument(context, &arguments[parameter], replacement,
                                           &invocation->token, base_hide, replacement_out);
            if (status != CTOOL_OK) {
                return status;
            }
            pp_apply_pending_space(replacement_out, old_tail, &pending_space);
            index += 2u;
            continue;
        }
        if (pp_token_is_paste_operator(replacement) == CTOOL_TRUE) {
            pp_token_t paste = pp_replacement_token(replacement, &invocation->token);
            status = pp_expand_list_append_special(context, replacement_out, PP_EXPAND_PASTE,
                                                   &paste, base_hide);
        } else if (parameter != PP_NOT_A_PARAMETER) {
            ctool_bool pasted =
                (index != 0u &&
                 pp_token_is_paste_operator(&macro->replacement[index - 1u]) == CTOOL_TRUE) ||
                        (index + 1u < macro->replacement_count &&
                         pp_token_is_paste_operator(&macro->replacement[index + 1u]) == CTOOL_TRUE)
                    ? CTOOL_TRUE
                    : CTOOL_FALSE;
            ctool_u32 argument_count =
                macro->parameter_count + (macro->variadic == CTOOL_TRUE ? 1u : 0u);
            if (arguments == (pp_macro_argument_t *)0 || parameter >= argument_count) {
                pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                        invocation->token.location.line, invocation->token.location.column,
                        "CupidC macro substitution parameter is invalid");
                return CTOOL_ERR_INTERNAL;
            }
            status = pp_append_argument_replacement(
                context, &arguments[parameter], pasted == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE,
                pasted, replacement, &invocation->token, base_hide, replacement_out);
        } else {
            pp_token_t token = pp_replacement_token(replacement, &invocation->token);
            status = pp_expand_list_append_copy(context, replacement_out, &token, base_hide);
        }
        if (status != CTOOL_OK) {
            return status;
        }
        if (replacement_out->count != old_count) {
            pp_apply_pending_space(replacement_out, old_tail, &pending_space);
        } else if (parameter != PP_NOT_A_PARAMETER &&
                   pp_token_is_paste_operator(replacement) == CTOOL_FALSE &&
                   replacement->leading_space == CTOOL_TRUE) {
            pending_space = CTOOL_TRUE;
        }
        index++;
    }
    replacement_out->trailing_space = pending_space;
    if (replacement_out->head != (pp_expand_node_t *)0) {
        replacement_out->head->token.leading_space = invocation->token.leading_space;
    }
    status = pp_resolve_pastes(context, replacement_out, &invocation->token);
    if (status == CTOOL_OK && replacement_out->head != (pp_expand_node_t *)0) {
        replacement_out->head->token.leading_space = invocation->token.leading_space;
    }
    return status;
}

static ctool_status_t pp_build_object_replacement(pp_context_t *context, pp_macro_t *macro,
                                                  pp_expand_node_t *invocation,
                                                  pp_expand_list_t *replacement_out) {
    const pp_hide_t *hide;
    ctool_status_t status =
        pp_hide_add(context, invocation->hide, macro, &invocation->token, &hide);
    if (status != CTOOL_OK) {
        return status;
    }
    return pp_build_replacement(context, macro, invocation, (pp_macro_argument_t *)0, hide,
                                replacement_out);
}

static ctool_status_t pp_build_function_replacement(pp_context_t *context, pp_macro_t *macro,
                                                    pp_expand_node_t *invocation,
                                                    pp_expand_node_t *close,
                                                    pp_macro_argument_t *arguments,
                                                    pp_expand_list_t *replacement_out) {
    const pp_hide_t *base_hide;
    ctool_status_t status = pp_hide_intersection(context, invocation->hide, close->hide,
                                                 &invocation->token, &base_hide);
    if (status == CTOOL_OK) {
        status = pp_hide_add(context, base_hide, macro, &invocation->token, &base_hide);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    return pp_build_replacement(context, macro, invocation, arguments, base_hide, replacement_out);
}

static ctool_status_t pp_expand_condition_defined(pp_context_t *context, pp_expand_list_t *work) {
    static const char zero[] = "0";
    static const char one[] = "1";
    pp_expand_node_t *operator_node = work->head;
    pp_expand_node_t *operand;
    ctool_bool parenthesized = CTOOL_FALSE;
    ctool_string_t spelling;
    pp_token_t number;
    pp_expand_list_t replacement;
    ctool_status_t status;
    if (operator_node->condition_defined == CTOOL_FALSE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_CONDITIONAL_EXPRESSION,
                operator_node->token.location.line, operator_node->token.location.column,
                "CupidC macro expansion produced a defined operator");
        return CTOOL_ERR_INPUT;
    }
    (void)pp_expand_list_pop(work);
    if (work->head != (pp_expand_node_t *)0 &&
        pp_token_equal_literal(&work->head->token, "(") == CTOOL_TRUE) {
        parenthesized = CTOOL_TRUE;
        (void)pp_expand_list_pop(work);
    }
    operand = work->head;
    if (operand == (pp_expand_node_t *)0 || operand->token.kind != CTOOL_C_PP_TOKEN_IDENTIFIER) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_CONDITIONAL_EXPRESSION,
                operator_node->token.location.line, operator_node->token.location.column,
                "CupidC defined requires one macro identifier");
        return CTOOL_ERR_INPUT;
    }
    status = pp_reject_reserved_variadic_identifier(context, &operand->token);
    if (status != CTOOL_OK) {
        return status;
    }
    (void)pp_expand_list_pop(work);
    if (parenthesized == CTOOL_TRUE) {
        if (work->head == (pp_expand_node_t *)0 ||
            pp_token_equal_literal(&work->head->token, ")") == CTOOL_FALSE) {
            pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_CONDITIONAL_EXPRESSION,
                    operator_node->token.location.line, operator_node->token.location.column,
                    "CupidC parenthesized defined operand is malformed");
            return CTOOL_ERR_INPUT;
        }
        (void)pp_expand_list_pop(work);
    }
    spelling.data =
        pp_macro_is_defined(context, operand->token.spelling) == CTOOL_TRUE ? one : zero;
    spelling.size = 1u;
    status = pp_generated_token(context, &operator_node->token, CTOOL_C_PP_TOKEN_NUMBER, spelling,
                                &number);
    if (status != CTOOL_OK) {
        return status;
    }
    pp_expand_list_zero(&replacement);
    status = pp_expand_list_append_copy(context, &replacement, &number, operator_node->hide);
    if (status != CTOOL_OK) {
        return status;
    }
    replacement.head->condition_defined = CTOOL_FALSE;
    pp_expand_list_prepend(work, &replacement);
    return CTOOL_OK;
}

ctool_status_t pp_expand_work(pp_context_t *context, pp_expand_list_t *work,
                                     pp_expand_list_t *private_output) {
    while (work->head != (pp_expand_node_t *)0) {
        pp_expand_node_t *node = work->head;
        pp_macro_t *macro = (pp_macro_t *)0;
        ctool_status_t status;
        if (node->kind != PP_EXPAND_TOKEN) {
            pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_MACRO_EXPANSION,
                    node->token.location.line, node->token.location.column,
                    "CupidC private macro operator escaped replacement resolution");
            return CTOOL_ERR_INTERNAL;
        }
        if (node->token.kind == CTOOL_C_PP_TOKEN_IDENTIFIER) {
            if (context->condition_expression == CTOOL_TRUE && context->expansion_depth == 0u &&
                pp_token_equal_literal(&node->token, "defined") == CTOOL_TRUE) {
                status = pp_expand_condition_defined(context, work);
                if (status != CTOOL_OK) {
                    return status;
                }
                continue;
            }
            status = pp_reject_reserved_variadic_identifier(context, &node->token);
            if (status != CTOOL_OK) {
                return status;
            }
            if (pp_name_is_predefined(node->token.spelling) == CTOOL_TRUE) {
                pp_expand_list_t replacement;
                node = pp_expand_list_pop(work);
                status = pp_build_predefined_replacement(context, &node->token, &replacement);
                if (status != CTOOL_OK) {
                    return status;
                }
                pp_expand_list_prepend(work, &replacement);
                continue;
            }
            macro = pp_macro_find(context, node->token.spelling);
            if (macro != (pp_macro_t *)0 && pp_hide_contains(node->hide, macro) == CTOOL_TRUE) {
                macro = (pp_macro_t *)0;
            }
        }
        if (macro == (pp_macro_t *)0 ||
            (macro->function_like == CTOOL_TRUE &&
             (node->next == (pp_expand_node_t *)0 ||
              pp_token_equal_literal(&node->next->token, "(") == CTOOL_FALSE))) {
            node = pp_expand_list_pop(work);
            if (private_output == (pp_expand_list_t *)0) {
                status = pp_output_append(context, &node->token);
            } else {
                pp_expand_list_append_node(private_output, node);
                status = CTOOL_OK;
            }
            if (status != CTOOL_OK) {
                return status;
            }
            continue;
        }
        if (macro->function_like == CTOOL_FALSE) {
            pp_expand_list_t replacement;
            ctool_bool invocation_space;
            node = pp_expand_list_pop(work);
            invocation_space = node->token.leading_space;
            status = pp_build_object_replacement(context, macro, node, &replacement);
            if (status != CTOOL_OK) {
                return status;
            }
            if (work->head != (pp_expand_node_t *)0 &&
                (replacement.trailing_space == CTOOL_TRUE ||
                 (replacement.head == (pp_expand_node_t *)0 && invocation_space == CTOOL_TRUE))) {
                work->head->token.leading_space = CTOOL_TRUE;
            }
            pp_expand_list_prepend(work, &replacement);
        } else {
            pp_expand_node_t *close;
            pp_macro_argument_t *arguments;
            ctool_u32 argument_count;
            ctool_u32 consumed = 0u;
            ctool_bool invocation_space = node->token.leading_space;
            pp_expand_node_t *cursor;
            pp_expand_list_t replacement;
            status = pp_collect_macro_arguments(context, macro, node, &close, &arguments,
                                                &argument_count);
            if (status == CTOOL_OK) {
                status = pp_expand_macro_arguments(context, macro, arguments, argument_count,
                                                   &node->token);
            }
            if (status == CTOOL_OK) {
                status = pp_build_function_replacement(context, macro, node, close, arguments,
                                                       &replacement);
            }
            if (status != CTOOL_OK) {
                return status;
            }
            cursor = node;
            for (;;) {
                consumed++;
                if (cursor == close) {
                    break;
                }
                cursor = cursor->next;
            }
            while (consumed != 0u) {
                (void)pp_expand_list_pop(work);
                consumed--;
            }
            if (work->head != (pp_expand_node_t *)0 &&
                (replacement.trailing_space == CTOOL_TRUE ||
                 (replacement.head == (pp_expand_node_t *)0 && invocation_space == CTOOL_TRUE))) {
                work->head->token.leading_space = CTOOL_TRUE;
            }
            pp_expand_list_prepend(work, &replacement);
        }
    }
    return CTOOL_OK;
}

ctool_status_t pp_emit_expanded_range(pp_context_t *context, const pp_token_t *tokens,
                                             ctool_u32 token_count) {
    pp_expand_list_t work;
    ctool_u32 index;
    ctool_status_t status;
    pp_expand_list_zero(&work);
    for (index = 0u; index < token_count; index++) {
        pp_token_t token;
        status = pp_presume_token(context, &tokens[index], &token);
        if (status != CTOOL_OK) {
            return status;
        }
        status = pp_reject_reserved_variadic_identifier(context, &token);
        if (status != CTOOL_OK) {
            return status;
        }
        status = pp_expand_list_append_copy(context, &work, &token, (const pp_hide_t *)0);
        if (status != CTOOL_OK) {
            return status;
        }
        work.tail->token.pack_alignment = context->pack_alignment;
    }
    return pp_expand_work(context, &work, (pp_expand_list_t *)0);
}
