/**
 * @file support.cc
 * @brief Manage compiler jobs, snapshots and source checks.
 *
 * Capture the parsed unit before emission so each mode can check it for
 * changes.
 */

#include "contract.h"
#include "tests/cupidc_source_spelling_fixture.h"

static const char active_align_up[] =
    "static inline uint32_t align_up(uint32_t val, uint32_t align) {\n"
    "  return (val + align - 1) & ~(align - 1);\n"
    "}\n";

static const char active_signed_bits_negation[] = "  return -(ctool_i32)((~value) + 1u);";

static const char active_signed_bits[] = "static ctool_i32 dis_signed_bits(ctool_u32 value) {\n"
                                         "  if (value <= 0x7fffffffu) {\n"
                                         "    return (ctool_i32)value;\n"
                                         "  }\n"
                                         "  if (value == 0x80000000u) {\n"
                                         "    return (-2147483647 - 1);\n"
                                         "  }\n"
                                         "  return -(ctool_i32)((~value) + 1u);\n"
                                         "}";

static const char active_dis_hex_body[] = "  static const char hex[] = \"0123456789ABCDEF\";\n"
                                          "  char text[8];\n"
                                          "  ctool_u32 index;\n"
                                          "  for (index = 0u; index < digits; index++) {\n"
                                          "    ctool_u32 shift = (digits - index - 1u) * 4u;\n"
                                          "    text[index] = hex[(value >> shift) & 0x0fu];\n"
                                          "  }";

static const char active_host_release[] =
    "static void ctool_host_release(void *context, void *allocation,\n"
    "                               ctool_u32 bytes) {\n"
    "  (void)context;\n"
    "  (void)bytes;\n"
    "  free(allocation);\n"
    "}\n";

static const char active_integer_mask[] =
    "ctool_u64 cfront_integer_mask(cfront_integer_kind_t kind) {\n"
    "  return cfront_integer_width(kind) == 32u ? 0xffffffffull\n"
    "                                           : 0xffffffffffffffffull;\n"
    "}\n";

static const char active_pp_if_signed_magnitude_arithmetic_object[] =
    "static ctool_u64 pp_if_signed_magnitude(ctool_u64 bits) {\n"
    "  return (bits & PP_IF_SIGN_BIT) != 0ull ? (~bits) + 1ull : bits;\n"
    "}\n";

static const char active_asm_wide_unary_arithmetic_object[] =
    "    if (expression->as.unary.op == ASM_EXPR_OP_POSITIVE) {\n"
    "      *value_out = right;\n"
    "    } else if (expression->as.unary.op == ASM_EXPR_OP_NEGATIVE) {\n"
    "      *value_out = 0ull - right;\n"
    "    } else {\n"
    "      *value_out = ~right;\n"
    "    }\n";

static const char active_cpu_frequency[] = "uint64_t get_cpu_freq(void) {\n"
                                           "    return tsc_freq;\n"
                                           "}\n";

static const char active_cpu_frequency_crlf[] = "uint64_t get_cpu_freq(void) {\r\n"
                                                "    return tsc_freq;\r\n"
                                                "}\r\n";

static const char active_initializer_success[] = "  return !cc->error;";

static const char active_sleep[] = "static void syscall_sleep_ms(uint32_t ms) {\n"
                                   "  uint32_t start = timer_get_uptime_ms();\n"
                                   "  while ((timer_get_uptime_ms() - start) < ms) {\n"
                                   "    process_yield();\n"
                                   "  }\n"
                                   "}";

static const char active_sleep_crlf[] = "static void syscall_sleep_ms(uint32_t ms) {\r\n"
                                        "  uint32_t start = timer_get_uptime_ms();\r\n"
                                        "  while ((timer_get_uptime_ms() - start) < ms) {\r\n"
                                        "    process_yield();\r\n"
                                        "  }\r\n"
                                        "}";

static const char active_for_header[] = "for (i = 0; i < 8; i = i + 1)";

static const char active_declaration_for_header[] = "for (int i = 0; i < total_sfnt; i = i + 1)";

static const char active_nested_declaration[] = "    const ctool_c_initializer_t *initializer =\n"
                                                "        &context->unit->initializers[index];\n"
                                                "    ctool_u32 child_offset;";

static const char active_nested_declaration_crlf[] =
    "    const ctool_c_initializer_t *initializer =\r\n"
    "        &context->unit->initializers[index];\r\n"
    "    ctool_u32 child_offset;";

static const char active_loop_continue[] =
    "    if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {\n"
    "      continue;\n"
    "    }";

static const char active_loop_continue_crlf[] =
    "    if (initializer->kind != CTOOL_C_INITIALIZER_LIST) {\r\n"
    "      continue;\r\n"
    "    }";

static const char active_loop_break[] = "      invalid_location = &initializer->location;\n"
                                        "      valid = CTOOL_FALSE;\n"
                                        "      break;\n"
                                        "    }";

static const char active_loop_break_crlf[] = "      invalid_location = &initializer->location;\r\n"
                                             "      valid = CTOOL_FALSE;\r\n"
                                             "      break;\r\n"
                                             "    }";

static const char active_linker_goto[] = "  ctool_status_t status = ld_find_entry(link, &entry);\n"
                                         "  if (status != CTOOL_OK) {\n"
                                         "    goto done;\n"
                                         "  }";

static const char active_linker_goto_crlf[] =
    "  ctool_status_t status = ld_find_entry(link, &entry);\r\n"
    "  if (status != CTOOL_OK) {\r\n"
    "    goto done;\r\n"
    "  }";

static const char active_linker_label[] =
    "done:\n"
    "  if (status != CTOOL_OK &&\n"
    "      ctool_job_diagnostic_count(link->job) == diagnostics_before) {";

static const char active_linker_label_crlf[] =
    "done:\r\n"
    "  if (status != CTOOL_OK &&\r\n"
    "      ctool_job_diagnostic_count(link->job) == diagnostics_before) {";

static const char active_invocation_body_call[] = "    status = body(&invocation, user_data);";

static const char active_wide_parameter_function[] =
    "ctool_status_t ctool_buffer_put_le64(ctool_buffer_t *buffer, "
    "ctool_u64 value) {";

static const char active_wide_put_body[] =
    "ctool_status_t ctool_buffer_put_le64(ctool_buffer_t *buffer, "
    "ctool_u64 value) {\n"
    "  ctool_u8 bytes[8];\n"
    "  ctool_u32 index;\n"
    "  for (index = 0; index < 8u; index++) {\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\n"
    "  }\n"
    "  return ctool_buffer_append(buffer, ctool_bytes(bytes, 8u));\n"
    "}";

static const char active_wide_put_body_crlf[] =
    "ctool_status_t ctool_buffer_put_le64(ctool_buffer_t *buffer, "
    "ctool_u64 value) {\r\n"
    "  ctool_u8 bytes[8];\r\n"
    "  ctool_u32 index;\r\n"
    "  for (index = 0; index < 8u; index++) {\r\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\r\n"
    "  }\r\n"
    "  return ctool_buffer_append(buffer, ctool_bytes(bytes, 8u));\r\n"
    "}";

static const char active_wide_patch_body[] =
    "ctool_status_t ctool_buffer_patch_le64(ctool_buffer_t *buffer,\n"
    "                                       ctool_u32 offset, ctool_u64 value) {\n"
    "  ctool_u8 bytes[8];\n"
    "  ctool_u32 index;\n"
    "  for (index = 0; index < 8u; index++) {\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\n"
    "  }\n"
    "  return ctool_buffer_patch(buffer, offset, bytes, 8u);\n"
    "}";

static const char active_wide_patch_body_crlf[] =
    "ctool_status_t ctool_buffer_patch_le64(ctool_buffer_t *buffer,\r\n"
    "                                       ctool_u32 offset, ctool_u64 value) {\r\n"
    "  ctool_u8 bytes[8];\r\n"
    "  ctool_u32 index;\r\n"
    "  for (index = 0; index < 8u; index++) {\r\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\r\n"
    "  }\r\n"
    "  return ctool_buffer_patch(buffer, offset, bytes, 8u);\r\n"
    "}";

static const char active_wide_argument_call[] =
    "              status = ctool_buffer_put_le64(output, evaluated);";

static const char active_linker_selector_call[] =
    "          selector(section, selector_context) == CTOOL_TRUE &&";

static const char active_doom_tick_loop[] = "\tdo\n"
                                            "\t{\n"
                                            "\t    nowtime = I_GetTime ();\n"
                                            "\t    tics = nowtime - wipestart;\n"
                                            "            I_Sleep(1);\n"
                                            "\t} while (tics <= 0);";

static const char active_doom_tick_loop_crlf[] = "\tdo\r\n"
                                                 "\t{\r\n"
                                                 "\t    nowtime = I_GetTime ();\r\n"
                                                 "\t    tics = nowtime - wipestart;\r\n"
                                                 "            I_Sleep(1);\r\n"
                                                 "\t} while (tics <= 0);";

int obj_test_check_status(ctool_status_t actual, ctool_status_t expected, const char *context) {
    if (actual == expected) {
        return 1;
    }
    (void)fprintf(stderr, "%s: expected %s, got %s\n", context, ctool_status_name(expected),
                  ctool_status_name(actual));
    return 0;
}

int obj_test_string_equal(ctool_string_t actual, const char *expected) {
    size_t expected_size = strlen(expected);
    return actual.size == (ctool_u32)expected_size &&
                   (expected_size == 0u || memcmp(actual.data, expected, expected_size) == 0)
               ? 1
               : 0;
}

int obj_test_arena_marks_equal(ctool_arena_mark_t left, ctool_arena_mark_t right) {
    return left.owner == right.owner && left.block == right.block && left.used == right.used &&
                   left.generation == right.generation
               ? 1
               : 0;
}

const ctool_elf32_section_t *obj_test_find_section(const ctool_elf32_object_t *object,
                                                   const char *name) {
    ctool_u32 index;
    for (index = 0u; index < object->section_count; index++) {
        if (obj_test_string_equal(object->sections[index].name, name) != 0) {
            return &object->sections[index];
        }
    }
    return (const ctool_elf32_section_t *)0;
}

const ctool_elf32_symbol_t *obj_test_find_symbol(const ctool_elf32_object_t *object,
                                                 const char *name) {
    ctool_u32 index;
    for (index = 0u; index < object->symbol_count; index++) {
        if (obj_test_string_equal(object->symbols[index].name, name) != 0) {
            return &object->symbols[index];
        }
    }
    return (const ctool_elf32_symbol_t *)0;
}

const ctool_elf32_symbol_t *obj_test_find_symbol_file_index(const ctool_elf32_object_t *object,
                                                            ctool_u32 file_index) {
    ctool_u32 index;
    if (object == NULL || object->symbols == NULL) {
        return (const ctool_elf32_symbol_t *)0;
    }
    for (index = 0u; index < object->symbol_count; index++) {
        if (object->symbols[index].file_index == file_index) {
            return &object->symbols[index];
        }
    }
    return (const ctool_elf32_symbol_t *)0;
}

int obj_test_open_job(const char *host_root, ctool_host_adapter_t *adapter,
                      ctool_job_config_t *config, ctool_job_t **job_out) {
    ctool_status_t status = ctool_host_adapter_init(adapter, host_root);
    if (!obj_test_check_status(status, CTOOL_OK, "host adapter init")) {
        return 0;
    }
    *config = ctool_host_job_config(adapter, ctool_default_limits());
    status = ctool_job_open(config, job_out);
    return obj_test_check_status(status, CTOOL_OK, "job open");
}

int obj_test_open_arena_job(const char *host_root, ctool_u32 arena_bytes,
                            ctool_host_adapter_t *adapter, ctool_job_config_t *config,
                            ctool_job_t **job_out) {
    ctool_limits_t limits = ctool_default_limits();
    ctool_status_t status = ctool_host_adapter_init(adapter, host_root);
    if (!obj_test_check_status(status, CTOOL_OK, "large host adapter init")) {
        return 0;
    }
    limits.arena_bytes = arena_bytes;
    *config = ctool_host_job_config(adapter, limits);
    status = ctool_job_open(config, job_out);
    return obj_test_check_status(status, CTOOL_OK, "large job open");
}

int obj_test_parse_source_features(ctool_job_t *job, const char *path, const char *text,
                                   ctool_bool gnu_extensions,
                                   ctool_bool implicit_function_declarations,
                                   ctool_bool compatibility_pointer_conversions,
                                   ctool_c_translation_unit_t *unit_out) {
    ctool_source_t source;
    ctool_c_pp_request_t pp_request;
    ctool_c_pp_result_t tape;
    ctool_c_parse_request_t parse_request;
    ctool_status_t status;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(job);
    size_t text_size = strlen(text);

    if (text_size > 0xffffffffu) {
        (void)fprintf(stderr, "%s: source is too large for the contract\n", path);
        return 0;
    }
    source.path.text = ctool_string(path);
    source.contents = ctool_bytes(text, (ctool_u32)text_size);
    (void)memset(&pp_request, 0, sizeof(pp_request));
    pp_request.mode = CTOOL_C_PP_MODE_C11;
    pp_request.gnu_extensions = gnu_extensions;
    pp_request.hosted_environment = CTOOL_FALSE;
    (void)memset(&tape, 0xa5, sizeof(tape));
    status = ctool_c_preprocess(job, &source, &pp_request, &tape);
    if (status != CTOOL_OK || tape.tokens == (const ctool_c_pp_token_t *)0 ||
        tape.token_count == 0u || ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "%s: preprocessing failed: %s\n", path, ctool_status_name(status));
        (void)ctool_job_render_diagnostics(job);
        return 0;
    }

    (void)memset(&parse_request, 0, sizeof(parse_request));
    parse_request.mode = CTOOL_C_PP_MODE_C11;
    parse_request.gnu_extensions = gnu_extensions;
    parse_request.implicit_function_declarations = implicit_function_declarations;
    parse_request.compatibility_pointer_conversions = compatibility_pointer_conversions;
    (void)memset(unit_out, 0xa5, sizeof(*unit_out));
    status = ctool_c_parse(job, &tape, &parse_request, unit_out);
    if (status != CTOOL_OK || ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "%s: parsing failed: %s\n", path, ctool_status_name(status));
        (void)ctool_job_render_diagnostics(job);
        return 0;
    }
    return 1;
}

int obj_test_parse_source_mode(ctool_job_t *job, const char *path, const char *text,
                               ctool_bool gnu_extensions, ctool_c_translation_unit_t *unit_out) {
    return obj_test_parse_source_features(job, path, text, gnu_extensions, CTOOL_FALSE, CTOOL_FALSE,
                                          unit_out);
}

int obj_test_parse_source(ctool_job_t *job, const char *path, const char *text,
                          ctool_c_translation_unit_t *unit_out) {
    return obj_test_parse_source_mode(job, path, text, CTOOL_FALSE, unit_out);
}

static int source_last_function_fingerprint_matches(const ctool_source_t *source,
                                                    const char *start_marker,
                                                    const char *next_function_marker,
                                                    size_t expected_size,
                                                    uint64_t expected_fingerprint) {
    const char *start = NULL;
    const char *candidate;
    const char *end;
    const char *cursor;
    size_t size = 0u;
    uint64_t fingerprint = UINT64_C(1469598103934665603);
    if (source == NULL || source->contents.data == NULL) {
        return 0;
    }
    candidate = strstr((const char *)source->contents.data, start_marker);
    while (candidate != NULL) {
        start = candidate;
        candidate = strstr(candidate + strlen(start_marker), start_marker);
    }
    if (start == NULL) {
        return 0;
    }
    end = strstr(start + strlen(start_marker), next_function_marker);
    if (end == NULL) {
        return 0;
    }
    while (end > start &&
           (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r' || end[-1] == '\n')) {
        end--;
    }
    for (cursor = start; cursor < end; cursor++) {
        if (*cursor == '\r') {
            continue;
        }
        fingerprint ^= (uint64_t)(unsigned char)*cursor;
        fingerprint *= UINT64_C(1099511628211);
        size++;
    }
    return size == expected_size && fingerprint == expected_fingerprint ? 1 : 0;
}

int obj_test_floating_arithmetic_active_source_is_unchanged(ctool_job_t *job) {
    ctool_path_t path;
    ctool_source_t source;
    ctool_status_t status;
    path.text = ctool_string("/kernel/cpu/libm.cc");
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    if (!obj_test_check_status(status, CTOOL_OK, "load active floating arithmetic source") ||
        !source_last_function_fingerprint_matches(&source, "double libm_tanh_impl(double x)",
                                                  "float libm_tanhf_impl(float x)", 138u,
                                                  UINT64_C(0x94de80f4498c577d))) {
        (void)fprintf(stderr, "the active libm tanh helper changed\n");
        return 0;
    }
    return 1;
}

int obj_test_floating_conversion_active_source_is_unchanged(ctool_job_t *job) {
    ctool_path_t path;
    ctool_source_t source;
    ctool_status_t status;
    path.text = ctool_string("/kernel/cpu/libm.cc");
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    if (!obj_test_check_status(status, CTOOL_OK, "load active floating conversion source") ||
        !source_last_function_fingerprint_matches(&source, "float libm_tanhf_impl(float x)",
                                                  "/* Task 26 asm wrappers", 162u,
                                                  UINT64_C(0x7203011b3486e40d))) {
        (void)fprintf(stderr, "the active libm tanhf helper changed\n");
        return 0;
    }
    return 1;
}

int object_source_spelling_contract(void) {
    return source_spelling_contract();
}

int obj_test_active_source_contains(ctool_job_t *job, const char *path_text,
                                    const char *load_context, const char *change_message,
                                    const char *expected, const char *alternate) {
    ctool_path_t path;
    ctool_source_t source;
    ctool_status_t status;
    path.text = ctool_string(path_text);
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    if (!obj_test_check_status(status, CTOOL_OK, load_context) || source.contents.data == NULL ||
        expected == NULL ||
        (source_find_spelling((const char *)source.contents.data, expected) == NULL &&
         (alternate == NULL ||
          source_find_spelling((const char *)source.contents.data, alternate) == NULL))) {
        (void)fprintf(stderr, "%s\n", change_message);
        return 0;
    }
    return 1;
}

int obj_test_active_source_contains_joined(ctool_job_t *job, const char *path_text,
                                           const char *load_context, const char *change_message,
                                           const char *expected_first,
                                           const char *expected_second) {
    size_t first_size;
    size_t second_size;
    char *joined;
    int found;
    if (expected_first == NULL || expected_second == NULL)
        return 0;
    first_size = strlen(expected_first);
    second_size = strlen(expected_second);
    if (first_size >= SIZE_MAX - second_size)
        return 0;
    joined = (char *)malloc(first_size + second_size + 1u);
    if (joined == NULL)
        return 0;
    (void)memcpy(joined, expected_first, first_size);
    (void)memcpy(joined + first_size, expected_second, second_size + 1u);
    found =
        obj_test_active_source_contains(job, path_text, load_context, change_message, joined, NULL);
    free(joined);
    return found;
}

int obj_test_active_object_sources_are_unchanged(ctool_job_t *job) {
    return obj_test_active_source_contains(job, "/kernel/mm/memory.cc", "load active memory source",
                                           "the active memory alignment helper changed",
                                           active_align_up, NULL) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupiddis_policy.cc", "load active disassembler source",
               "the active signed-bit conversion changed",
               active_signed_bits + sizeof("static ") - 1u, NULL) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupiddis_render_metadata.cc", "load active disassembler source",
               "the active fixed-width hexadecimal helper changed", active_dis_hex_body, NULL) &&
           obj_test_active_source_contains(
               job, "/kernel/lang/cupidc_declarations.cc", "load active private CupidC source",
               "the active initializer result changed", active_initializer_success, NULL) &&
           obj_test_active_source_contains(
               job, "/kernel/core/syscall.cc", "load active syscall source",
               "the active sleep helper changed", active_sleep, active_sleep_crlf) &&
           obj_test_active_source_contains(job, "/kernel/doom/src/d_main.cc",
                                           "load active Doom display source",
                                           "the active Doom tick loop changed",
                                           active_doom_tick_loop, active_doom_tick_loop_crlf) &&
           obj_test_active_source_contains(
               job, "/src/apps/bin/browser/url_hash.cc", "load active browser for loop",
               "the active browser for loop changed", active_for_header, NULL) &&
           obj_test_active_source_contains(job, "/src/apps/bin/browser/woff.cc",
                                           "load active browser declaration loop",
                                           "the active browser declaration loop changed",
                                           active_declaration_for_header, NULL) &&
           obj_test_active_source_contains(job, "/toolchain/cupidc_ir.cc",
                                           "load active CupidC IR source",
                                           "the active CupidC IR continue changed",
                                           active_loop_continue, active_loop_continue_crlf) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidc_ir.cc", "load active CupidC IR source",
               "the active CupidC IR break changed", active_loop_break, active_loop_break_crlf) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidc_ir.cc", "load active CupidC IR source",
               "the active CupidC IR nested declaration changed", active_nested_declaration,
               active_nested_declaration_crlf) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidld.cc", "load active linker source",
               "the active linker goto changed", active_linker_goto, active_linker_goto_crlf) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidld.cc", "load active linker source",
               "the active linker label changed", active_linker_label, active_linker_label_crlf) &&
           obj_test_active_source_contains(job, "/toolchain/ctool.cc", "load active core source",
                                           "the active invocation callback changed",
                                           active_invocation_body_call, NULL) &&
           obj_test_active_source_contains(job, "/toolchain/ctool.cc", "load active core source",
                                           "the active wide parameter function changed",
                                           active_wide_parameter_function, NULL) &&
           obj_test_active_source_contains(job, "/toolchain/ctool.cc", "load active core source",
                                           "the active wide put helper changed",
                                           active_wide_put_body, active_wide_put_body_crlf) &&
           obj_test_active_source_contains(job, "/toolchain/ctool.cc", "load active core source",
                                           "the active wide patch helper changed",
                                           active_wide_patch_body, active_wide_patch_body_crlf) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidasm_layout.cc", "load active assembler source",
               "the active wide argument call changed", active_wide_argument_call, NULL) &&
           obj_test_active_source_contains(job, "/toolchain/cupidasm_expr.cc",
                                           "load active assembler source",
                                           "the active wide unary branch changed",
                                           active_asm_wide_unary_arithmetic_object, NULL) &&
           obj_test_active_source_contains(job, "/toolchain/cupidc_pp_condition.cc",
                                           "load active preprocessor arithmetic source",
                                           "the active preprocessor magnitude helper changed",
                                           active_pp_if_signed_magnitude_arithmetic_object, NULL) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidld.cc", "load active linker source",
               "the active linker selector callback changed", active_linker_selector_call, NULL) &&
           obj_test_active_source_contains(
               job, "/toolchain/ctool_host.cc", "load active host source",
               "the active host release helper changed", active_host_release, NULL) &&
           obj_test_active_source_contains(
               job, "/toolchain/cupidc_frontend_constant_expression.cc", "load active CupidC frontend source",
               "the active integer mask helper changed", active_integer_mask, NULL) &&
           obj_test_active_source_contains(
               job, "/kernel/audio/nuked_opl3.h", "load active Nuked OPL3 header",
               "the active Nuked OPL3 declaration changed",
               "void OPL3_Generate4Ch(opl3_chip *chip, int16_t *buf4);", NULL) &&
           obj_test_active_source_contains(job, "/kernel/audio/nuked_opl3.cc",
                                           "load active Nuked OPL3 source",
                                           "the active Nuked OPL3 inline definition changed",
                                           "inline void OPL3_Generate4Ch(opl3_chip *chip, int16_t "
                                           "*buf4)",
                                           NULL) &&
           obj_test_active_source_contains(job, "/kernel/core/kernel.cc",
                                           "load active CPU frequency source",
                                           "the active CPU frequency helper changed",
                                           active_cpu_frequency, active_cpu_frequency_crlf);
}

char *obj_test_make_align_up_fixture(void) {
    static const char prefix[] =
        "typedef unsigned int uint32_t;\n"
        "static uint32_t align_up(uint32_t val, uint32_t align) __attribute__((used));\n";
    size_t size = sizeof(prefix) - 1u + sizeof(active_align_up);
    char *text = (char *)malloc(size);
    if (text != NULL) {
        (void)memcpy(text, prefix, sizeof(prefix) - 1u);
        (void)memcpy(text + sizeof(prefix) - 1u, active_align_up, sizeof(active_align_up));
    }
    return text;
}

char *obj_test_make_do_fixture(void) {
    static const char prefix[] = "int I_GetTime(void);\n"
                                 "void I_Sleep(int delay);\n"
                                 "static void doom_wait_tick(int wipestart) {\n"
                                 "  int nowtime;\n"
                                 "  int tics;\n";
    static const char suffix[] = "\n}\n";
    size_t size = sizeof(prefix) - 1u + sizeof(active_doom_tick_loop) - 1u + sizeof(suffix);
    char *text = (char *)malloc(size);
    if (text != NULL) {
        size_t offset = sizeof(prefix) - 1u;
        (void)memcpy(text, prefix, offset);
        (void)memcpy(text + offset, active_doom_tick_loop, sizeof(active_doom_tick_loop) - 1u);
        offset += sizeof(active_doom_tick_loop) - 1u;
        (void)memcpy(text + offset, suffix, sizeof(suffix));
    }
    return text;
}

char *obj_test_make_integer_cast_fixture(void) {
    static const char prefix[] = "typedef signed int ctool_i32;\n"
                                 "typedef unsigned int ctool_u32;\n"
                                 "ctool_i32 signed_bits_magnitude(ctool_u32 value) {\n";
    static const char suffix[] = "\n}\n"
                                 "ctool_u32 unsigned_bits(ctool_i32 value) {\n"
                                 "  return (ctool_u32)value;\n"
                                 "}\n";
    size_t size = sizeof(prefix) - 1u + sizeof(active_signed_bits_negation) - 1u + sizeof(suffix);
    char *text = (char *)malloc(size);
    if (text != NULL) {
        size_t offset = sizeof(prefix) - 1u;
        (void)memcpy(text, prefix, offset);
        (void)memcpy(text + offset, active_signed_bits_negation,
                     sizeof(active_signed_bits_negation) - 1u);
        offset += sizeof(active_signed_bits_negation) - 1u;
        (void)memcpy(text + offset, suffix, sizeof(suffix));
    }
    return text;
}

char *obj_test_make_signed_bits_fixture(void) {
    static const char prefix[] = "typedef signed int ctool_i32;\n"
                                 "typedef unsigned int ctool_u32;\n";
    size_t size = sizeof(prefix) - 1u + sizeof(active_signed_bits) + 1u;
    char *text = (char *)malloc(size);
    if (text != NULL) {
        size_t offset = sizeof(prefix) - 1u;
        (void)memcpy(text, prefix, offset);
        (void)memcpy(text + offset, active_signed_bits, sizeof(active_signed_bits) - 1u);
        offset += sizeof(active_signed_bits) - 1u;
        text[offset++] = '\n';
        text[offset] = '\0';
    }
    return text;
}

int obj_test_copy_array(const void *source, ctool_u32 count, size_t item_size, void **copy_out) {
    size_t bytes;
    void *copy;
    *copy_out = NULL;
    if (count == 0u) {
        return 1;
    }
    if (item_size > SIZE_MAX / (size_t)count) {
        return 0;
    }
    bytes = item_size * (size_t)count;
    copy = malloc(bytes);
    if (copy == NULL) {
        return 0;
    }
    (void)memcpy(copy, source, bytes);
    *copy_out = copy;
    return 1;
}

int obj_test_take_unit_snapshot(const ctool_c_translation_unit_t *unit, unit_snapshot_t *snapshot) {
    void *bindings = NULL;
    void *object_definitions = NULL;
    void *block_bindings = NULL;
    void *initializers = NULL;
    void *initializer_elements = NULL;
    void *labels = NULL;
    void *function_definitions = NULL;
    void *statements = NULL;
    void *statement_children = NULL;
    void *assemblies = NULL;
    void *file_assemblies = NULL;
    void *assembly_operands = NULL;
    void *expressions = NULL;
    void *expression_children = NULL;
    (void)memset(snapshot, 0, sizeof(*snapshot));
    snapshot->unit = *unit;
    if (obj_test_copy_array(unit->bindings, unit->binding_count, sizeof(*unit->bindings),
                            &bindings) == 0 ||
        obj_test_copy_array(unit->object_definitions, unit->object_definition_count,
                            sizeof(*unit->object_definitions), &object_definitions) == 0 ||
        obj_test_copy_array(unit->block_bindings, unit->block_binding_count,
                            sizeof(*unit->block_bindings), &block_bindings) == 0 ||
        obj_test_copy_array(unit->initializers, unit->initializer_count,
                            sizeof(*unit->initializers), &initializers) == 0 ||
        obj_test_copy_array(unit->initializer_elements, unit->initializer_element_count,
                            sizeof(*unit->initializer_elements), &initializer_elements) == 0 ||
        obj_test_copy_array(unit->labels, unit->label_count, sizeof(*unit->labels), &labels) == 0 ||
        obj_test_copy_array(unit->function_definitions, unit->function_definition_count,
                            sizeof(*unit->function_definitions), &function_definitions) == 0 ||
        obj_test_copy_array(unit->statements, unit->statement_count, sizeof(*unit->statements),
                            &statements) == 0 ||
        obj_test_copy_array(unit->statement_children, unit->statement_child_count,
                            sizeof(*unit->statement_children), &statement_children) == 0 ||
        obj_test_copy_array(unit->assemblies, unit->assembly_count, sizeof(*unit->assemblies),
                            &assemblies) == 0 ||
        obj_test_copy_array(unit->file_assemblies, unit->file_assembly_count,
                            sizeof(*unit->file_assemblies), &file_assemblies) == 0 ||
        obj_test_copy_array(unit->assembly_operands, unit->assembly_operand_count,
                            sizeof(*unit->assembly_operands), &assembly_operands) == 0 ||
        obj_test_copy_array(unit->expressions, unit->expression_count, sizeof(*unit->expressions),
                            &expressions) == 0 ||
        obj_test_copy_array(unit->expression_children, unit->expression_child_count,
                            sizeof(*unit->expression_children), &expression_children) == 0) {
        free(expression_children);
        free(expressions);
        free(assembly_operands);
        free(file_assemblies);
        free(assemblies);
        free(statement_children);
        free(statements);
        free(function_definitions);
        free(labels);
        free(initializer_elements);
        free(initializers);
        free(block_bindings);
        free(object_definitions);
        free(bindings);
        (void)memset(snapshot, 0, sizeof(*snapshot));
        return 0;
    }
    snapshot->bindings = (ctool_c_binding_t *)bindings;
    snapshot->object_definitions = (ctool_c_object_definition_t *)object_definitions;
    snapshot->block_bindings = (ctool_c_block_binding_t *)block_bindings;
    snapshot->initializers = (ctool_c_initializer_t *)initializers;
    snapshot->initializer_elements = (ctool_c_initializer_element_t *)initializer_elements;
    snapshot->labels = (ctool_c_label_t *)labels;
    snapshot->function_definitions = (ctool_c_function_definition_t *)function_definitions;
    snapshot->statements = (ctool_c_statement_t *)statements;
    snapshot->statement_children = (ctool_u32 *)statement_children;
    snapshot->assemblies = (ctool_c_assembly_t *)assemblies;
    snapshot->file_assemblies = (ctool_c_assembly_t *)file_assemblies;
    snapshot->assembly_operands = (ctool_c_assembly_operand_t *)assembly_operands;
    snapshot->expressions = (ctool_c_expression_t *)expressions;
    snapshot->expression_children = (ctool_u32 *)expression_children;
    return 1;
}

int obj_test_unit_snapshot_matches(const unit_snapshot_t *snapshot,
                                   const ctool_c_translation_unit_t *unit) {
    return memcmp(&snapshot->unit, unit, sizeof(*unit)) == 0 &&
                   (unit->binding_count == 0u ||
                    memcmp(snapshot->bindings, unit->bindings,
                           (size_t)unit->binding_count * sizeof(*unit->bindings)) == 0) &&
                   (unit->object_definition_count == 0u ||
                    memcmp(snapshot->object_definitions, unit->object_definitions,
                           (size_t)unit->object_definition_count *
                               sizeof(*unit->object_definitions)) == 0) &&
                   (unit->block_binding_count == 0u ||
                    memcmp(snapshot->block_bindings, unit->block_bindings,
                           (size_t)unit->block_binding_count * sizeof(*unit->block_bindings)) ==
                        0) &&
                   (unit->initializer_count == 0u ||
                    memcmp(snapshot->initializers, unit->initializers,
                           (size_t)unit->initializer_count * sizeof(*unit->initializers)) == 0) &&
                   (unit->initializer_element_count == 0u ||
                    memcmp(snapshot->initializer_elements, unit->initializer_elements,
                           (size_t)unit->initializer_element_count *
                               sizeof(*unit->initializer_elements)) == 0) &&
                   (unit->label_count == 0u ||
                    memcmp(snapshot->labels, unit->labels,
                           (size_t)unit->label_count * sizeof(*unit->labels)) == 0) &&
                   (unit->function_definition_count == 0u ||
                    memcmp(snapshot->function_definitions, unit->function_definitions,
                           (size_t)unit->function_definition_count *
                               sizeof(*unit->function_definitions)) == 0) &&
                   (unit->statement_count == 0u ||
                    memcmp(snapshot->statements, unit->statements,
                           (size_t)unit->statement_count * sizeof(*unit->statements)) == 0) &&
                   (unit->statement_child_count == 0u ||
                    memcmp(snapshot->statement_children, unit->statement_children,
                           (size_t)unit->statement_child_count *
                               sizeof(*unit->statement_children)) == 0) &&
                   (unit->assembly_count == 0u ||
                    memcmp(snapshot->assemblies, unit->assemblies,
                           (size_t)unit->assembly_count * sizeof(*unit->assemblies)) == 0) &&
                   (unit->file_assembly_count == 0u ||
                    memcmp(snapshot->file_assemblies, unit->file_assemblies,
                           (size_t)unit->file_assembly_count * sizeof(*unit->file_assemblies)) ==
                        0) &&
                   (unit->assembly_operand_count == 0u ||
                    memcmp(snapshot->assembly_operands, unit->assembly_operands,
                           (size_t)unit->assembly_operand_count *
                               sizeof(*unit->assembly_operands)) == 0) &&
                   (unit->expression_count == 0u ||
                    memcmp(snapshot->expressions, unit->expressions,
                           (size_t)unit->expression_count * sizeof(*unit->expressions)) == 0) &&
                   (unit->expression_child_count == 0u ||
                    memcmp(snapshot->expression_children, unit->expression_children,
                           (size_t)unit->expression_child_count *
                               sizeof(*unit->expression_children)) == 0)
               ? 1
               : 0;
}

void obj_test_dispose_unit_snapshot(unit_snapshot_t *snapshot) {
    free(snapshot->expression_children);
    free(snapshot->expressions);
    free(snapshot->assembly_operands);
    free(snapshot->file_assemblies);
    free(snapshot->assemblies);
    free(snapshot->statement_children);
    free(snapshot->statements);
    free(snapshot->function_definitions);
    free(snapshot->labels);
    free(snapshot->initializer_elements);
    free(snapshot->initializers);
    free(snapshot->block_bindings);
    free(snapshot->object_definitions);
    free(snapshot->bindings);
    (void)memset(snapshot, 0, sizeof(*snapshot));
}

int obj_test_expect_new_diagnostic(const ctool_job_t *job, ctool_u32 before, ctool_u32 code,
                                   const char *expected_message, const char *context) {
    const ctool_diagnostic_t *diagnostic;
    if (ctool_job_diagnostic_count(job) != before + 1u) {
        (void)fprintf(stderr, "%s: expected one diagnostic\n", context);
        return 0;
    }
    diagnostic = ctool_job_diagnostic(job, before);
    if (diagnostic == (const ctool_diagnostic_t *)0 || diagnostic->severity != CTOOL_DIAG_ERROR ||
        diagnostic->code != code || diagnostic->message.size == 0u ||
        (expected_message != NULL &&
         obj_test_string_equal(diagnostic->message, expected_message) == 0)) {
        (void)fprintf(stderr, "%s: diagnostic differs\n", context);
        return 0;
    }
    return 1;
}

int obj_test_expect_object_failure(ctool_job_t *job, const ctool_c_translation_unit_t *unit,
                                   ctool_buffer_t *output, ctool_status_t expected_status,
                                   ctool_u32 expected_code, const char *expected_message,
                                   const char *context) {
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(job);
    ctool_arena_mark_t mark = ctool_arena_mark(ctool_job_arena(job));
    ctool_status_t status = ctool_c_emit_object(job, unit, output);
    if (!obj_test_check_status(status, expected_status, context) ||
        ctool_buffer_view(output).size != 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        !obj_test_expect_new_diagnostic(job, diagnostic_count, expected_code, expected_message,
                                        context)) {
        (void)fprintf(stderr, "%s: failure transaction differs\n", context);
        return 0;
    }
    return 1;
}

int obj_test_expect_object_failure_preserves_unit(
    ctool_job_t *job, const ctool_c_translation_unit_t *unit, ctool_buffer_t *output,
    ctool_status_t expected_status, ctool_u32 expected_code, const char *expected_message,
    const char *context) {
    unit_snapshot_t snapshot;
    int matches;
    if (obj_test_take_unit_snapshot(unit, &snapshot) == 0) {
        (void)fprintf(stderr, "%s: input snapshot allocation failed\n", context);
        return 0;
    }
    matches = obj_test_expect_object_failure(job, unit, output, expected_status, expected_code,
                                             expected_message, context) &&
              obj_test_unit_snapshot_matches(&snapshot, unit) != 0;
    obj_test_dispose_unit_snapshot(&snapshot);
    return matches;
}

int obj_test_expect_object_success_preserves_unit(ctool_job_t *job,
                                                  const ctool_c_translation_unit_t *unit,
                                                  ctool_buffer_t *output, const char *context) {
    unit_snapshot_t snapshot;
    ctool_u32 diagnostic_count = ctool_job_diagnostic_count(job);
    ctool_arena_mark_t mark = ctool_arena_mark(ctool_job_arena(job));
    ctool_status_t status;
    int matches;
    if (ctool_buffer_view(output).size != 0u || obj_test_take_unit_snapshot(unit, &snapshot) == 0) {
        (void)fprintf(stderr, "%s: success setup differs\n", context);
        return 0;
    }
    status = ctool_c_emit_object(job, unit, output);
    matches = obj_test_check_status(status, CTOOL_OK, context) &&
              ctool_buffer_view(output).size != 0u &&
              ctool_job_diagnostic_count(job) == diagnostic_count &&
              obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) != 0 &&
              obj_test_unit_snapshot_matches(&snapshot, unit) != 0;
    if (matches == 0) {
        (void)fprintf(stderr, "%s: success transaction differs\n", context);
    }
    obj_test_dispose_unit_snapshot(&snapshot);
    return matches;
}

int obj_test_expect_integer_initializer_rejection_and_recovery(
    ctool_job_t *job, const ctool_c_translation_unit_t *forged_unit,
    const ctool_c_translation_unit_t *valid_unit, ctool_buffer_t *scratch, ctool_bytes_t expected,
    const char *context, int *validation_red) {
    ctool_bytes_t recovered;
    int rejected;
    ctool_u32 attempt;
    if (validation_red == NULL) {
        return 0;
    }
    for (attempt = 0u; attempt < 2u; attempt++) {
        rejected = obj_test_expect_object_failure_preserves_unit(
            job, forged_unit, scratch, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit", context);
        if (rejected == 0) {
            *validation_red = 1;
        }
        if (ctool_buffer_rewind(scratch, 0u) != CTOOL_OK ||
            !obj_test_expect_object_success_preserves_unit(
                job, valid_unit, scratch, "ordinary INTEGER initializer recovery")) {
            return 0;
        }
        recovered = ctool_buffer_view(scratch);
        if (recovered.size != expected.size ||
            memcmp(recovered.data, expected.data, (size_t)expected.size) != 0) {
            (void)fprintf(stderr, "%s: recovery object differs\n", context);
            return 0;
        }
        if (ctool_buffer_rewind(scratch, 0u) != CTOOL_OK) {
            return 0;
        }
    }
    return 1;
}

int obj_test_symbol_matches(const ctool_elf32_symbol_t *symbol, ctool_u32 file_index,
                            ctool_u32 binding, ctool_u32 type,
                            ctool_elf32_symbol_placement_t placement, ctool_u32 section_file_index,
                            ctool_u32 value, ctool_u32 size) {
    return symbol != (const ctool_elf32_symbol_t *)0 && symbol->file_index == file_index &&
                   symbol->binding == binding && symbol->type == type &&
                   symbol->visibility == CTOOL_ELF32_VIS_DEFAULT &&
                   symbol->placement == placement &&
                   symbol->section_file_index == section_file_index && symbol->value == value &&
                   symbol->size == size
               ? 1
               : 0;
}

int obj_test_decode_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                             const ctool_elf32_symbol_t *symbol,
                             const ctool_x86_mnemonic_t *expected, ctool_u32 expected_count,
                             const ctool_u8 *expected_bytes, ctool_u32 expected_size,
                             const ctool_u32 *expected_branch_targets,
                             ctool_u32 expected_branch_count, const char *context) {
    ctool_u32 cursor = 0u;
    ctool_u32 branch_index = 0u;
    ctool_u32 index;
    if (text == NULL || symbol == NULL || symbol->value > text->contents.size ||
        symbol->size > text->contents.size - symbol->value) {
        (void)fprintf(stderr, "%s: function range differs\n", context);
        return 0;
    }
    if (symbol->size != expected_size ||
        (expected_size != 0u &&
         memcmp(text->contents.data + symbol->value, expected_bytes, (size_t)expected_size) != 0)) {
        (void)fprintf(stderr, "%s: exact machine bytes differ\n", context);
        return 0;
    }
    for (index = 0u; index < expected_count; index++) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining;
        ctool_status_t status;
        if (cursor >= symbol->size) {
            (void)fprintf(stderr, "%s: instruction stream ended early\n", context);
            return 0;
        }
        remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.instruction.mnemonic != expected[index]) {
            (void)fprintf(stderr,
                          "%s: instruction %u at %u differs: expected %s, got %s; "
                          "bytes %02x %02x %02x %02x\n",
                          context, index, cursor, ctool_x86_mnemonic_name(expected[index]).data,
                          status == CTOOL_OK && decoded.kind == CTOOL_X86_DECODE_KNOWN
                              ? ctool_x86_mnemonic_name(decoded.instruction.mnemonic).data
                              : "invalid",
                          remaining.size > 0u ? remaining.data[0] : 0u,
                          remaining.size > 1u ? remaining.data[1] : 0u,
                          remaining.size > 2u ? remaining.data[2] : 0u,
                          remaining.size > 3u ? remaining.data[3] : 0u);
            return 0;
        }
        if (expected[index] == CTOOL_X86_MN_JE || expected[index] == CTOOL_X86_MN_JMP) {
            int64_t target;
            int32_t displacement;
            if (branch_index >= expected_branch_count || expected_branch_targets == NULL ||
                decoded.instruction.operand_count != 1u ||
                decoded.instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
                decoded.instruction.operands[0].as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
                decoded.encoding.field_count != 1u ||
                decoded.encoding.fields[0].kind != CTOOL_X86_FIELD_RELATIVE ||
                decoded.encoding.fields[0].byte_width != 4u) {
                (void)fprintf(stderr, "%s: branch %u shape differs\n", context, branch_index);
                return 0;
            }
            displacement = (int32_t)decoded.instruction.operands[0].as.value.bits;
            target = (int64_t)cursor + (int64_t)decoded.consumed + (int64_t)displacement;
            if (target != (int64_t)expected_branch_targets[branch_index] ||
                decoded.encoding.fields[0].encoded_addend != displacement) {
                (void)fprintf(stderr, "%s: branch %u target differs: expected %u, got %lld\n",
                              context, branch_index, expected_branch_targets[branch_index],
                              (long long)target);
                return 0;
            }
            branch_index++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || branch_index != expected_branch_count) {
        (void)fprintf(stderr, "%s: trailing function bytes differ\n", context);
        return 0;
    }
    return 1;
}

int obj_test_bytes_contain(ctool_bytes_t haystack, const ctool_u8 *needle, ctool_u32 needle_size) {
    ctool_u32 offset;
    if (needle == NULL || needle_size == 0u || needle_size > haystack.size ||
        haystack.data == NULL) {
        return 0;
    }
    for (offset = 0u; offset <= haystack.size - needle_size; offset++) {
        if (memcmp(haystack.data + offset, needle, (size_t)needle_size) == 0) {
            return 1;
        }
    }
    return 0;
}

int obj_test_symbol_bytes_contain(const ctool_elf32_section_t *section,
                                  const ctool_elf32_symbol_t *symbol, const ctool_u8 *needle,
                                  ctool_u32 needle_size) {
    ctool_bytes_t contents;
    if (section == NULL || symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        symbol->section_file_index != section->file_index ||
        symbol->value > section->contents.size ||
        symbol->size > section->contents.size - symbol->value) {
        return 0;
    }
    contents = ctool_bytes(section->contents.data + symbol->value, symbol->size);
    return obj_test_bytes_contain(contents, needle, needle_size);
}

static ctool_u32 text_occurrence_count(const char *text, const char *fragment) {
    ctool_u32 count = 0u;
    const char *end;
    if (text == NULL || fragment == NULL || fragment[0] == '\0') {
        return 0u;
    }
    while ((text = source_find_spelling_end(text, fragment, &end)) != NULL) {
        count++;
        text = end;
    }
    return count;
}

int obj_test_bit_field_promotion_active_sources_are_unchanged(ctool_job_t *job) {
    ctool_path_t path;
    ctool_source_t source;
    ctool_status_t status;
    path.text = ctool_string("/kernel/doom/src/i_video.h");
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    if (!obj_test_check_status(status, CTOOL_OK, "load active Doom color declaration") ||
        source.contents.data == NULL ||
        source_find_spelling((const char *)source.contents.data, "    uint32_t b:8;") == NULL ||
        source_find_spelling((const char *)source.contents.data, "    uint32_t g:8;") == NULL ||
        source_find_spelling((const char *)source.contents.data, "    uint32_t r:8;") == NULL ||
        source_find_spelling((const char *)source.contents.data, "    uint32_t a:8;") == NULL) {
        (void)fprintf(stderr, "the active Doom color declaration changed\n");
        return 0;
    }
    path.text = ctool_string("/kernel/doom/src/i_video.cc");
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    if (!obj_test_check_status(status, CTOOL_OK, "load active Doom color promotions") ||
        source.contents.data == NULL ||
        text_occurrence_count((const char *)source.contents.data, "c.r >> 3") != 1u ||
        text_occurrence_count((const char *)source.contents.data, "c.g >> 2") != 1u ||
        text_occurrence_count((const char *)source.contents.data, "c.b >> 3") != 2u ||
        text_occurrence_count((const char *)source.contents.data, "(c.r & 0xF8) << 8") != 1u ||
        text_occurrence_count((const char *)source.contents.data, "(c.g & 0xFC) << 3") != 1u ||
        text_occurrence_count((const char *)source.contents.data, "c.r << s_Fb.red.offset") != 1u ||
        text_occurrence_count((const char *)source.contents.data, "c.g << s_Fb.green.offset") !=
            1u ||
        text_occurrence_count((const char *)source.contents.data, "c.b << s_Fb.blue.offset") !=
            1u) {
        (void)fprintf(stderr, "the active Doom color promotions changed\n");
        return 0;
    }
    return 1;
}
