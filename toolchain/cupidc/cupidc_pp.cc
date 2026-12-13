/**
 * @file cupidc_pp.cc
 * @brief Run a CupidC preprocessing request.
 *
 * Validates the request, tracks source locations and diagnostics, and owns
 * macro definitions and the output token tape.
 */

#include "cupidc_pp_internal.h"

static void pp_zero_result(ctool_c_pp_result_t *result) {
    result->tokens = (const ctool_c_pp_token_t *)0;
    result->token_count = 0u;
}

ctool_bool pp_is_alpha(char character) {
    return ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
            character == '_')
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool pp_is_digit(char character) {
    return character >= '0' && character <= '9' ? CTOOL_TRUE : CTOOL_FALSE;
}

ctool_bool pp_is_alnum(char character) {
    return pp_is_alpha(character) == CTOOL_TRUE || pp_is_digit(character) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool pp_is_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' || character == '\v' ||
                   character == '\f'
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool pp_string_is_identifier(ctool_string_t value) {
    ctool_u32 index;
    if (value.data == (const char *)0 || value.size == 0u ||
        pp_is_alpha(value.data[0]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (index = 1u; index < value.size; index++) {
        if (pp_is_alnum(value.data[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

static ctool_bool pp_translation_date_is_valid(ctool_string_t value) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    static const ctool_u32 month_days[] = {31u, 28u, 31u, 30u, 31u, 30u,
                                           31u, 31u, 30u, 31u, 30u, 31u};
    ctool_u32 month;
    ctool_u32 day;
    ctool_u32 year = 0u;
    ctool_u32 maximum_day;
    ctool_u32 index;
    if (value.size == 0u) {
        return CTOOL_TRUE;
    }
    if (value.data == (const char *)0 || value.size != 11u || value.data[3] != ' ' ||
        value.data[6] != ' ' ||
        (value.data[4] != ' ' && pp_is_digit(value.data[4]) == CTOOL_FALSE) ||
        pp_is_digit(value.data[5]) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (month = 0u; month < 12u; month++) {
        if (value.data[0] == months[month * 3u] && value.data[1] == months[month * 3u + 1u] &&
            value.data[2] == months[month * 3u + 2u]) {
            break;
        }
    }
    if (month == 12u) {
        return CTOOL_FALSE;
    }
    day = (value.data[4] == ' ' ? 0u : (ctool_u32)(value.data[4] - '0') * 10u) +
          (ctool_u32)(value.data[5] - '0');
    if (day == 0u || (day < 10u && value.data[4] != ' ') || (day >= 10u && value.data[4] == ' ')) {
        return CTOOL_FALSE;
    }
    for (index = 7u; index < 11u; index++) {
        if (pp_is_digit(value.data[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
        year = year * 10u + (ctool_u32)(value.data[index] - '0');
    }
    if (year == 0u) {
        return CTOOL_FALSE;
    }
    maximum_day = month_days[month];
    if (month == 1u && (year % 400u == 0u || (year % 4u == 0u && year % 100u != 0u))) {
        maximum_day = 29u;
    }
    return day <= maximum_day ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool pp_translation_time_is_valid(ctool_string_t value) {
    ctool_u32 hour;
    ctool_u32 minute;
    ctool_u32 second;
    ctool_u32 index;
    if (value.size == 0u) {
        return CTOOL_TRUE;
    }
    if (value.data == (const char *)0 || value.size != 8u || value.data[2] != ':' ||
        value.data[5] != ':') {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < 8u; index++) {
        if (index != 2u && index != 5u && pp_is_digit(value.data[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    hour = (ctool_u32)(value.data[0] - '0') * 10u + (ctool_u32)(value.data[1] - '0');
    minute = (ctool_u32)(value.data[3] - '0') * 10u + (ctool_u32)(value.data[4] - '0');
    second = (ctool_u32)(value.data[6] - '0') * 10u + (ctool_u32)(value.data[7] - '0');
    return hour <= 23u && minute <= 59u && second <= 60u ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_status_t pp_validate_request(const ctool_source_t *source,
                                          const ctool_c_pp_request_t *request,
                                          const ctool_c_pp_result_t *result,
                                          const ctool_limits_t *limits) {
    ctool_u32 index;
    if (source == (const ctool_source_t *)0 || request == (const ctool_c_pp_request_t *)0 ||
        result == (const ctool_c_pp_result_t *)0 || limits == (const ctool_limits_t *)0 ||
        source->path.text.data == (const char *)0 || source->path.text.size == 0u ||
        (source->contents.data == (const ctool_u8 *)0 && source->contents.size != 0u) ||
        (request->mode != CTOOL_C_PP_MODE_C11 && request->mode != CTOOL_C_PP_MODE_CUPID) ||
        (request->hosted_environment != CTOOL_FALSE && request->hosted_environment != CTOOL_TRUE) ||
        (request->gnu_extensions != CTOOL_FALSE && request->gnu_extensions != CTOOL_TRUE) ||
        pp_translation_date_is_valid(request->translation_date) == CTOOL_FALSE ||
        pp_translation_time_is_valid(request->translation_time) == CTOOL_FALSE ||
        (request->include_root_count != 0u &&
         request->include_roots == (const ctool_c_pp_include_root_t *)0) ||
        (request->forced_include_count != 0u &&
         request->forced_includes == (const ctool_path_t *)0) ||
        (request->macro_action_count != 0u &&
         request->macro_actions == (const ctool_c_pp_macro_action_t *)0)) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (source->path.text.size > limits->path_bytes ||
        source->contents.size > limits->source_bytes) {
        return CTOOL_ERR_LIMIT;
    }
    if (ctool_path_is_canonical(&source->path) == CTOOL_FALSE) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    for (index = 0u; index < request->include_root_count; index++) {
        const ctool_c_pp_include_root_t *root = &request->include_roots[index];
        if (root->directory.text.data == (const char *)0 || root->directory.text.size == 0u ||
            root->forms == 0u ||
            (root->forms & ~(CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE)) != 0u) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
        if (root->directory.text.size > limits->path_bytes) {
            return CTOOL_ERR_LIMIT;
        }
        if (ctool_path_is_canonical(&root->directory) == CTOOL_FALSE) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
    }
    for (index = 0u; index < request->forced_include_count; index++) {
        if (request->forced_includes[index].text.data == (const char *)0 ||
            request->forced_includes[index].text.size == 0u) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
        if (request->forced_includes[index].text.size > limits->path_bytes) {
            return CTOOL_ERR_LIMIT;
        }
        if (ctool_path_is_canonical(&request->forced_includes[index]) == CTOOL_FALSE) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
    }
    for (index = 0u; index < request->macro_action_count; index++) {
        const ctool_c_pp_macro_action_t *action = &request->macro_actions[index];
        if ((action->kind != CTOOL_C_PP_MACRO_DEFINE && action->kind != CTOOL_C_PP_MACRO_UNDEF) ||
            action->name.data == (const char *)0 || action->name.size == 0u ||
            (action->replacement.data == (const char *)0 && action->replacement.size != 0u) ||
            (action->kind == CTOOL_C_PP_MACRO_UNDEF && action->replacement.size != 0u)) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
        if (action->name.size > limits->source_bytes ||
            action->replacement.size > limits->source_bytes) {
            return CTOOL_ERR_LIMIT;
        }
        if (pp_string_is_identifier(action->name) == CTOOL_FALSE) {
            return CTOOL_ERR_INVALID_ARGUMENT;
        }
    }
    return CTOOL_OK;
}

void pp_fail(pp_context_t *context, ctool_status_t status, ctool_u32 code, ctool_u32 line,
                    ctool_u32 column, const char *message) {
    if (context->failure_status != CTOOL_OK) {
        return;
    }
    context->failure_status = status;
    context->failure_code = code;
    context->failure_line = line;
    context->failure_column = column;
    context->failure_path = context->path;
    context->failure_message = message;
}

ctool_status_t pp_presume_token(pp_context_t *context, const pp_token_t *source,
                                       pp_token_t *token_out) {
    pp_location_frame_t *frame = context->location_frame;
    ctool_u32 delta;
    *token_out = *source;
    if (source->location_presumed == CTOOL_TRUE) {
        return CTOOL_OK;
    }
    if (frame == (pp_location_frame_t *)0) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_LINE, source->physical_location.line,
                source->physical_location.column,
                "CupidC presumed source location has no active source");
        return CTOOL_ERR_INTERNAL;
    }
    if (source->physical_location.line < frame->physical_anchor) {
        pp_fail(context, CTOOL_ERR_INTERNAL, CTOOL_C_PP_DIAG_LINE, source->physical_location.line,
                source->physical_location.column,
                "CupidC presumed source location moved before its line anchor");
        return CTOOL_ERR_INTERNAL;
    }
    delta = source->physical_location.line - frame->physical_anchor;
    if (frame->presumed_anchor > 0xffffffffu - delta) {
        pp_fail(context, CTOOL_ERR_OVERFLOW, CTOOL_C_PP_DIAG_LINE, source->physical_location.line,
                source->physical_location.column, "CupidC presumed source line overflows 32 bits");
        return CTOOL_ERR_OVERFLOW;
    }
    token_out->location.path = frame->presumed_name;
    token_out->location.line = frame->presumed_anchor + delta;
    token_out->location.column = source->physical_location.column;
    token_out->location_presumed = CTOOL_TRUE;
    return CTOOL_OK;
}

void pp_fail_at_location(pp_context_t *context, ctool_status_t status, ctool_u32 code,
                                ctool_c_pp_location_t location, const char *message) {
    ctool_string_t previous_path = context->path;
    context->path = location.path;
    pp_fail(context, status, code, location.line, location.column, message);
    context->path = previous_path;
}

ctool_status_t pp_fail_at_token(pp_context_t *context, ctool_status_t status, ctool_u32 code,
                                       const pp_token_t *token, const char *message) {
    pp_token_t presumed;
    ctool_status_t mapped = pp_presume_token(context, token, &presumed);
    if (mapped != CTOOL_OK) {
        return mapped;
    }
    pp_fail_at_location(context, status, code, presumed.location, message);
    return status;
}

static ctool_status_t pp_publish_failure(pp_context_t *context) {
    ctool_diagnostic_t diagnostic;
    ctool_status_t emitted;
    if (context->failure_status == CTOOL_OK) {
        return CTOOL_OK;
    }
    diagnostic.severity = CTOOL_DIAG_ERROR;
    diagnostic.code = context->failure_code;
    diagnostic.path = context->failure_path;
    diagnostic.line = context->failure_line;
    diagnostic.column = context->failure_column;
    diagnostic.message = ctool_string(context->failure_message);
    emitted = ctool_job_emit(context->job, &diagnostic);
    return emitted == CTOOL_OK ? context->failure_status : emitted;
}

ctool_bool pp_string_equal(ctool_string_t left, ctool_string_t right) {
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

void pp_copy_characters(char *destination, ctool_string_t source) {
    ctool_u32 index;
    for (index = 0u; index < source.size; index++) {
        destination[index] = source.data[index];
    }
}

static ctool_bool pp_string_equal_literal(ctool_string_t value, const char *literal) {
    ctool_u32 size = 0u;
    while (literal[size] != '\0') {
        size++;
    }
    return pp_string_equal(value, (ctool_string_t){literal, size});
}

ctool_bool pp_token_equal_literal(const pp_token_t *token, const char *literal) {
    return pp_string_equal_literal(token->spelling, literal);
}

ctool_bool pp_token_is_stringify_operator(const pp_token_t *token) {
    return pp_token_equal_literal(token, "#") == CTOOL_TRUE ||
                   pp_token_equal_literal(token, "%:") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool pp_token_is_paste_operator(const pp_token_t *token) {
    return pp_token_equal_literal(token, "##") == CTOOL_TRUE ||
                   pp_token_equal_literal(token, "%:%:") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool pp_name_is_predefined(ctool_string_t name) {
    return pp_string_equal_literal(name, "__FILE__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__LINE__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__DATE__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__TIME__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__STDC__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__STDC_HOSTED__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__STDC_VERSION__") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_RELAXED") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_CONSUME") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_ACQUIRE") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_RELEASE") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_ACQ_REL") == CTOOL_TRUE ||
                   pp_string_equal_literal(name, "__ATOMIC_SEQ_CST") == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_bool pp_name_is_variadic_identifier(ctool_string_t name) {
    return pp_string_equal_literal(name, "__VA_ARGS__");
}

ctool_status_t pp_reject_reserved_variadic_identifier(pp_context_t *context,
                                                             const pp_token_t *token) {
    if (token->kind != CTOOL_C_PP_TOKEN_IDENTIFIER ||
        pp_name_is_variadic_identifier(token->spelling) == CTOOL_FALSE) {
        return CTOOL_OK;
    }
    return pp_fail_at_token(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_EXPANSION, token,
                            "CupidC __VA_ARGS__ is reserved for variadic macro replacement lists");
}

static pp_macro_t *pp_macro_entry(pp_context_t *context, ctool_string_t name) {
    pp_macro_t *macro = context->macros;
    while (macro != (pp_macro_t *)0) {
        if (pp_string_equal(macro->name, name) == CTOOL_TRUE) {
            return macro;
        }
        macro = macro->next;
    }
    return (pp_macro_t *)0;
}

pp_macro_t *pp_macro_find(pp_context_t *context, ctool_string_t name) {
    pp_macro_t *macro = pp_macro_entry(context, name);
    return macro != (pp_macro_t *)0 && macro->defined == CTOOL_TRUE ? macro : (pp_macro_t *)0;
}

ctool_bool pp_macro_is_defined(pp_context_t *context, ctool_string_t name) {
    return pp_name_is_predefined(name) == CTOOL_TRUE ||
                   pp_macro_find(context, name) != (pp_macro_t *)0
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool pp_parameter_index(const ctool_string_t *parameters, ctool_u32 parameter_count,
                                     ctool_string_t name, ctool_u32 *index_out) {
    ctool_u32 index;
    for (index = 0u; index < parameter_count; index++) {
        if (pp_string_equal(parameters[index], name) == CTOOL_TRUE) {
            *index_out = index;
            return CTOOL_TRUE;
        }
    }
    return CTOOL_FALSE;
}

static ctool_bool pp_replacement_parameter_index(const ctool_string_t *parameters,
                                                 ctool_u32 parameter_count, ctool_bool variadic,
                                                 ctool_string_t name, ctool_u32 *index_out) {
    if (pp_parameter_index(parameters, parameter_count, name, index_out) == CTOOL_TRUE) {
        return CTOOL_TRUE;
    }
    if (variadic == CTOOL_TRUE && pp_name_is_variadic_identifier(name) == CTOOL_TRUE) {
        *index_out = parameter_count;
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_bool pp_macro_replacement_equal(const pp_macro_t *macro, ctool_bool function_like,
                                             const ctool_string_t *parameters,
                                             ctool_u32 parameter_count, ctool_bool variadic,
                                             const pp_token_t *replacement,
                                             ctool_u32 replacement_count) {
    ctool_u32 index;
    if (macro->function_like != function_like || macro->variadic != variadic ||
        macro->parameter_count != parameter_count ||
        macro->replacement_count != replacement_count) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < parameter_count; index++) {
        if (pp_string_equal(macro->parameters[index], parameters[index]) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    for (index = 0u; index < replacement_count; index++) {
        if (macro->replacement[index].kind != replacement[index].kind ||
            (index != 0u &&
             macro->replacement[index].leading_space != replacement[index].leading_space) ||
            pp_string_equal(macro->replacement[index].spelling, replacement[index].spelling) ==
                CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t pp_define_macro(pp_context_t *context, ctool_string_t name,
                                      ctool_bool function_like, const ctool_string_t *parameters,
                                      ctool_u32 parameter_count, ctool_bool variadic,
                                      const pp_token_t *replacement, ctool_u32 replacement_count,
                                      ctool_u32 line, ctool_u32 column) {
    pp_macro_t *existing;
    pp_macro_t *macro;
    ctool_string_t *parameter_copy = (ctool_string_t *)0;
    ctool_u32 *replacement_parameters = (ctool_u32 *)0;
    ctool_bool *parameter_expanded = (ctool_bool *)0;
    ctool_u32 total_parameter_count = parameter_count + (variadic == CTOOL_TRUE ? 1u : 0u);
    ctool_u32 index;
    ctool_status_t status;
    if (pp_name_is_predefined(name) == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC predefined macros cannot be redefined");
        return CTOOL_ERR_INPUT;
    }
    if (pp_string_equal_literal(name, "defined") == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC defined operator cannot be used as a macro name");
        return CTOOL_ERR_INPUT;
    }
    if (pp_name_is_variadic_identifier(name) == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC __VA_ARGS__ is reserved for variadic macro replacement lists");
        return CTOOL_ERR_INPUT;
    }
    if (variadic == CTOOL_FALSE) {
        for (index = 0u; index < replacement_count; index++) {
            if (replacement[index].kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
                pp_name_is_variadic_identifier(replacement[index].spelling) == CTOOL_TRUE) {
                pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                        replacement[index].location.line, replacement[index].location.column,
                        "CupidC __VA_ARGS__ is reserved for variadic macro replacement lists");
                return CTOOL_ERR_INPUT;
            }
        }
    }
    for (index = 0u; index < replacement_count; index++) {
        if (pp_token_is_paste_operator(&replacement[index]) == CTOOL_TRUE &&
            (index == 0u || index + 1u == replacement_count)) {
            pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_PASTE,
                    replacement[index].location.line, replacement[index].location.column,
                    "CupidC macro paste cannot be first or last in a replacement");
            return CTOOL_ERR_INPUT;
        }
        if (function_like == CTOOL_TRUE &&
            pp_token_is_stringify_operator(&replacement[index]) == CTOOL_TRUE) {
            ctool_u32 parameter = 0u;
            if (index + 1u == replacement_count ||
                replacement[index + 1u].kind != CTOOL_C_PP_TOKEN_IDENTIFIER ||
                pp_replacement_parameter_index(parameters, parameter_count, variadic,
                                               replacement[index + 1u].spelling,
                                               &parameter) == CTOOL_FALSE) {
                pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION,
                        replacement[index].location.line, replacement[index].location.column,
                        "CupidC macro stringification requires a parameter");
                return CTOOL_ERR_INPUT;
            }
        }
    }
    existing = pp_macro_find(context, name);
    if (existing != (pp_macro_t *)0) {
        if (pp_macro_replacement_equal(existing, function_like, parameters, parameter_count,
                                       variadic, replacement, replacement_count) == CTOOL_TRUE) {
            return CTOOL_OK;
        }
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_REDEFINITION, line, column,
                "CupidC macro has a different redefinition");
        return CTOOL_ERR_INPUT;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*macro),
                                    (ctool_u32)sizeof(void *), (void **)&macro);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                "CupidC macro storage limit exceeded");
        return status;
    }
    status = ctool_arena_copy_string(ctool_job_arena(context->job), name, &macro->name);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                "CupidC macro name storage limit exceeded");
        return status;
    }
    if (parameter_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), parameter_count,
                                        (ctool_u32)sizeof(*parameter_copy),
                                        (ctool_u32)sizeof(void *), (void **)&parameter_copy);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                    "CupidC macro parameter storage limit exceeded");
            return status;
        }
        for (index = 0u; index < parameter_count; index++) {
            status = ctool_arena_copy_string(ctool_job_arena(context->job), parameters[index],
                                             &parameter_copy[index]);
            if (status != CTOOL_OK) {
                pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                        "CupidC macro parameter name storage limit exceeded");
                return status;
            }
        }
    }
    if (total_parameter_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), total_parameter_count,
                                        (ctool_u32)sizeof(*parameter_expanded),
                                        (ctool_u32)sizeof(*parameter_expanded),
                                        (void **)&parameter_expanded);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                    "CupidC macro parameter-use storage limit exceeded");
            return status;
        }
    }
    if (function_like == CTOOL_TRUE && replacement_count != 0u) {
        status = ctool_arena_alloc_zero(ctool_job_arena(context->job), replacement_count,
                                        (ctool_u32)sizeof(*replacement_parameters),
                                        (ctool_u32)sizeof(*replacement_parameters),
                                        (void **)&replacement_parameters);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                    "CupidC macro substitution-plan storage limit exceeded");
            return status;
        }
        for (index = 0u; index < replacement_count; index++) {
            ctool_u32 parameter = PP_NOT_A_PARAMETER;
            if (replacement[index].kind == CTOOL_C_PP_TOKEN_IDENTIFIER &&
                pp_replacement_parameter_index(parameter_copy, parameter_count, variadic,
                                               replacement[index].spelling,
                                               &parameter) == CTOOL_TRUE) {
                ctool_bool stringified =
                    index != 0u && function_like == CTOOL_TRUE &&
                            pp_token_is_stringify_operator(&replacement[index - 1u]) == CTOOL_TRUE
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
                ctool_bool pasted =
                    (index != 0u &&
                     pp_token_is_paste_operator(&replacement[index - 1u]) == CTOOL_TRUE) ||
                            (index + 1u < replacement_count &&
                             pp_token_is_paste_operator(&replacement[index + 1u]) == CTOOL_TRUE)
                        ? CTOOL_TRUE
                        : CTOOL_FALSE;
                if (stringified == CTOOL_FALSE && pasted == CTOOL_FALSE) {
                    parameter_expanded[parameter] = CTOOL_TRUE;
                }
            }
            replacement_parameters[index] = parameter;
        }
    }
    macro->defined = CTOOL_TRUE;
    macro->function_like = function_like;
    macro->variadic = variadic;
    macro->parameters = parameter_copy;
    macro->parameter_count = parameter_count;
    macro->replacement = replacement;
    macro->replacement_parameters = replacement_parameters;
    macro->parameter_expanded = parameter_expanded;
    macro->replacement_count = replacement_count;
    macro->next = context->macros;
    context->macros = macro;
    return CTOOL_OK;
}

ctool_status_t pp_define_object_macro(pp_context_t *context, ctool_string_t name,
                                             const pp_token_t *replacement,
                                             ctool_u32 replacement_count, ctool_u32 line,
                                             ctool_u32 column) {
    return pp_define_macro(context, name, CTOOL_FALSE, (const ctool_string_t *)0, 0u, CTOOL_FALSE,
                           replacement, replacement_count, line, column);
}

ctool_status_t pp_undefine_macro(pp_context_t *context, ctool_string_t name, ctool_u32 line,
                                        ctool_u32 column) {
    pp_macro_t *macro;
    ctool_status_t status;
    if (pp_name_is_predefined(name) == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC predefined macros cannot be undefined");
        return CTOOL_ERR_INPUT;
    }
    if (pp_string_equal_literal(name, "defined") == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC defined operator cannot be used as a macro name");
        return CTOOL_ERR_INPUT;
    }
    if (pp_name_is_variadic_identifier(name) == CTOOL_TRUE) {
        pp_fail(context, CTOOL_ERR_INPUT, CTOOL_C_PP_DIAG_MACRO_DEFINITION, line, column,
                "CupidC __VA_ARGS__ is reserved for variadic macro replacement lists");
        return CTOOL_ERR_INPUT;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*macro),
                                    (ctool_u32)sizeof(void *), (void **)&macro);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                "CupidC macro storage limit exceeded");
        return status;
    }
    status = ctool_arena_copy_string(ctool_job_arena(context->job), name, &macro->name);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, line, column,
                "CupidC macro name storage limit exceeded");
        return status;
    }
    macro->defined = CTOOL_FALSE;
    macro->next = context->macros;
    context->macros = macro;
    return CTOOL_OK;
}

ctool_status_t pp_output_append(pp_context_t *context, const pp_token_t *token) {
    pp_output_chunk_t *chunk = context->output_tail;
    ctool_c_pp_token_t *output;
    ctool_status_t status;
    if (context->output_count == PP_TOKEN_LIMIT) {
        pp_fail(context, CTOOL_ERR_LIMIT, CTOOL_C_PP_DIAG_LIMIT, token->location.line,
                token->location.column, "CupidC expanded token limit exceeded");
        return CTOOL_ERR_LIMIT;
    }
    if (chunk == (pp_output_chunk_t *)0 || chunk->count == PP_OUTPUT_CHUNK_TOKENS) {
        status =
            ctool_arena_alloc_zero(ctool_job_arena(context->job), 1u, (ctool_u32)sizeof(*chunk),
                                   (ctool_u32)sizeof(void *), (void **)&chunk);
        if (status != CTOOL_OK) {
            pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, token->location.line,
                    token->location.column, "CupidC expanded token storage limit exceeded");
            return status;
        }
        if (context->output_tail == (pp_output_chunk_t *)0) {
            context->output_head = chunk;
        } else {
            context->output_tail->next = chunk;
        }
        context->output_tail = chunk;
    }
    output = &chunk->tokens[chunk->count];
    output->kind = token->kind;
    output->spelling = token->spelling;
    output->location = token->location;
    output->physical_location = token->physical_location;
    output->pack_alignment = token->pack_alignment;
    chunk->count++;
    context->output_count++;
    return CTOOL_OK;
}

static ctool_status_t pp_publish_output(pp_context_t *context, ctool_c_pp_result_t *result) {
    pp_output_chunk_t *chunk;
    ctool_c_pp_token_t *tokens;
    ctool_u32 offset = 0u;
    ctool_u32 index;
    ctool_status_t status;
    if (context->output_count == 0u) {
        return CTOOL_OK;
    }
    status = ctool_arena_alloc_zero(ctool_job_arena(context->job), context->output_count,
                                    (ctool_u32)sizeof(*tokens), (ctool_u32)sizeof(void *),
                                    (void **)&tokens);
    if (status != CTOOL_OK) {
        pp_fail(context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC result token storage limit exceeded");
        return status;
    }
    chunk = context->output_head;
    while (chunk != (pp_output_chunk_t *)0) {
        for (index = 0u; index < chunk->count; index++) {
            tokens[offset] = chunk->tokens[index];
            offset++;
        }
        chunk = chunk->next;
    }
    result->tokens = tokens;
    result->token_count = context->output_count;
    return CTOOL_OK;
}

ctool_status_t ctool_c_preprocess(ctool_job_t *job, const ctool_source_t *primary,
                                  const ctool_c_pp_request_t *request,
                                  ctool_c_pp_result_t *result_out) {
    pp_context_t context;
    ctool_source_t primary_source;
    ctool_arena_t *arena;
    ctool_arena_mark_t mark;
    ctool_status_t status;
    ctool_status_t published;
    ctool_status_t rewound;
    ctool_string_t path_copy;
    pp_source_cache_t *primary_cache;
    const ctool_limits_t *limits;

    if (result_out != (ctool_c_pp_result_t *)0) {
        pp_zero_result(result_out);
    }
    if (job == (ctool_job_t *)0) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    limits = ctool_job_limits(job);
    status = pp_validate_request(primary, request, result_out, limits);
    if (status != CTOOL_OK) {
        ctool_diagnostic_t diagnostic;
        diagnostic.severity = CTOOL_DIAG_ERROR;
        diagnostic.code =
            status == CTOOL_ERR_LIMIT ? CTOOL_C_PP_DIAG_LIMIT : CTOOL_C_PP_DIAG_INVALID_REQUEST;
        diagnostic.path =
            primary != (const ctool_source_t *)0 && primary->path.text.size <= limits->path_bytes &&
                    ctool_path_is_canonical(&primary->path) == CTOOL_TRUE
                ? primary->path.text
                : (limits->path_bytes >= 7u ? ctool_string("/cupidc") : ctool_string("/"));
        diagnostic.line = 0u;
        diagnostic.column = 0u;
        diagnostic.message = ctool_string(status == CTOOL_ERR_LIMIT
                                              ? "CupidC preprocessing request exceeds job limits"
                                              : "invalid CupidC preprocessing request");
        (void)ctool_job_emit(job, &diagnostic);
        return status;
    }
    arena = ctool_job_arena(job);
    mark = ctool_arena_mark(arena);
    context.job = job;
    context.source = primary;
    context.request = request;
    context.path = primary->path.text;
    context.failure_path = primary->path.text;
    context.include_operand = (char *)0;
    context.line_operand = (char *)0;
    context.macros = (pp_macro_t *)0;
    context.sources = (pp_source_cache_t *)0;
    context.source_entry = (pp_source_cache_t *)0;
    context.presumed_names = (pp_presumed_name_t *)0;
    context.location_frame = (pp_location_frame_t *)0;
    context.pack_stack = (pp_pack_frame_t *)0;
    context.free_pack_frames = (pp_pack_frame_t *)0;
    context.output_head = (pp_output_chunk_t *)0;
    context.output_tail = (pp_output_chunk_t *)0;
    context.output_count = 0u;
    context.include_depth = 0u;
    context.expansion_depth = 0u;
    context.expansion_node_count = 0u;
    context.pack_depth = 0u;
    context.pack_alignment = 0u;
    context.condition_expression = CTOOL_FALSE;
    context.failure_status = CTOOL_OK;
    context.failure_code = 0u;
    context.failure_line = 0u;
    context.failure_column = 0u;
    context.failure_message = "CupidC preprocessing failed";
    primary_source = *primary;

    status = ctool_arena_copy_string(arena, primary->path.text, &path_copy);
    if (status != CTOOL_OK) {
        pp_fail(&context, status, CTOOL_C_PP_DIAG_LIMIT, 0u, 0u,
                "CupidC preprocessing path storage limit exceeded");
    }
    if (status == CTOOL_OK) {
        context.path = path_copy;
        primary_source.path.text = path_copy;
        context.source = &primary_source;
    }
    if (status == CTOOL_OK) {
        status = pp_source_cache_add(&context, &primary_source, &primary_cache);
    }
    if (status == CTOOL_OK) {
        status = pp_install_macro_actions(&context);
    }
    if (status == CTOOL_OK) {
        status = pp_process_forced_includes(&context);
    }
    if (status == CTOOL_OK) {
        status = pp_process_source(&context, &primary_source);
    }
    if (status == CTOOL_OK) {
        status = pp_publish_output(&context, result_out);
    }
    if (status == CTOOL_OK) {
        return CTOOL_OK;
    }

    pp_zero_result(result_out);
    published = context.failure_status != CTOOL_OK ? pp_publish_failure(&context) : status;
    rewound = ctool_arena_rewind(arena, mark);
    return rewound == CTOOL_OK ? published : rewound;
}
