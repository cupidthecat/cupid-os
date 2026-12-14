/**
 * @file static_data.cc
 * @brief Test repeatable object emission and recovery from invalid input.
 *
 * Reuse one job across successful writes, rejected units and retries.
 */

#include "contract.h"
#include "modes.h"
#include "validation.h"

int run_static_data(const char *host_root) {
    static const char source_text[] = "extern int imported;\n"
                                      "extern void callback(void);\n"
                                      "static unsigned local_word = 0x11223344u;\n"
                                      "static _Atomic unsigned atomic_word = 0x55667788u;\n"
                                      "char message[4] = \"ok\";\n"
                                      "static int hidden_zero;\n"
                                      "int common_zero;\n"
                                      "int *imported_pointer = &imported;\n"
                                      "void (*hook)(void) = callback;\n";
    static const char function_text[] =
        "typedef unsigned int ctool_u32;\n"
        "typedef int ctool_bool;\n"
        "#define CTOOL_FALSE 0\n"
        "#define CTOOL_TRUE 1\n"
        "int function_data = 7;\n"
        "int implemented(void) { return 42; }\n"
        "static ctool_bool cemit_add_overflows(ctool_u32 left, "
        "ctool_u32 right) {\n"
        "  return left > 0xffffffffu - right ? CTOOL_TRUE : CTOOL_FALSE;\n"
        "}\n"
        "int signed_greater(int left, int right) { return left > right; }\n"
        "static void idle(void) {}\n"
        "static int local_target(void) { return 9; }\n"
        "int call_local(void) { return local_target(); }\n"
        "extern int external_sum(int left, int right);\n"
        "int call_external(int left, int right) {\n"
        "  return external_sum(left, right);\n"
        "}\n"
        "extern int external_three(int first, int second, int third);\n"
        "int call_nested(int left, int middle, int right) {\n"
        "  return external_three(left, call_local(), right);\n"
        "}\n"
        "extern void external_sink(int value);\n"
        "void call_void(int value) { external_sink(value); }\n"
        "int add2(int x, int y) {\n"
        "    return x + y;\n"
        "}\n"
        "typedef unsigned int uint32_t;\n"
        "typedef enum { false = 0, true = 1 } bool;\n"
        "extern uint32_t timer_get_uptime_ms(void);\n"
        "uint32_t vga_flip_time_probe(uint32_t prior_value) {\n"
        "  uint32_t now = timer_get_uptime_ms();\n"
        "  register uint32_t prior = prior_value;\n"
        "  auto uint32_t unused;\n"
        "  return now + prior;\n"
        "}\n"
        "extern int initializer_sum(int left, int right);\n"
        "int local_call_probe(int prior_value) {\n"
        "  int value = initializer_sum(prior_value, 2);\n"
        "  return value;\n"
        "}\n"
        "int uninitialized_local_probe(void) {\n"
        "  auto int value;\n"
        "  return value;\n"
        "}\n"
        "static uint32_t last_flip_ms = 0;\n"
        "bool vga_flip_ready(void) {\n"
        "  uint32_t now = timer_get_uptime_ms();\n"
        "  return (now - last_flip_ms) >= 16u;\n"
        "}\n"
        "extern uint32_t external_clock;\n"
        "uint32_t read_external_clock(void) { return external_clock; }\n"
        "int signed_greater_equal(int left, int right) {\n"
        "  return left >= right;\n"
        "}\n"
        "static ctool_bool cemit_power_of_two(ctool_u32 value) {\n"
        "  return value != 0u && (value & (value - 1u)) == 0u ? CTOOL_TRUE\n"
        "                                                     : CTOOL_FALSE;\n"
        "}\n"
        "static ctool_bool cfront_bool_valid(ctool_bool value) {\n"
        "  return value == CTOOL_FALSE || value == CTOOL_TRUE ? CTOOL_TRUE\n"
        "                                                      : CTOOL_FALSE;\n"
        "}\n";
    static const char unsupported_function_text[] = "int unsupported(void) { return 1; }\n";
    static const char wide_selection_text[] = "int choose_wide(void) {\n"
                                              "  if (1LL) return 1;\n"
                                              "  return 0;\n"
                                              "}\n";
    static const char selection_edge_text[] = "int unreachable_tail(int value) {\n"
                                              "  return 0;\n"
                                              "  if (value) return 1;\n"
                                              "}\n"
                                              "void maybe_return(int value) {\n"
                                              "  if (value) return;\n"
                                              "}\n";
    static const char nonvoid_selection_fallthrough_text[] = "int maybe_value(int value) {\n"
                                                             "  if (value) return 1;\n"
                                                             "}\n";
    static const char while_text[] = "typedef unsigned int uint32_t;\n"
                                     "uint32_t timer_get_uptime_ms(void);\n"
                                     "void process_yield(void);\n"
                                     "static void syscall_sleep_ms(uint32_t ms) {\n"
                                     "  uint32_t start = timer_get_uptime_ms();\n"
                                     "  while ((timer_get_uptime_ms() - start) < ms) {\n"
                                     "    process_yield();\n"
                                     "  }\n"
                                     "}\n";
    static const char wide_while_text[] = "void wait_wide(void) { while (1LL) {} }\n";
    static const char wide_do_text[] = "void do_wide(void) { do {} while (1LL); }\n";
    static const char for_text[] = "static int url_hash_loop(void) {\n"
                                   "  int i;\n"
                                   "  for (i = 0; i < 8; i = i + 1) {\n"
                                   "    i;\n"
                                   "  }\n"
                                   "  return i;\n"
                                   "}\n"
                                   "void break_loop(int value) {\n"
                                   "  for (;;) {\n"
                                   "    if (value) break;\n"
                                   "  }\n"
                                   "}\n"
                                   "void break_do(int value) {\n"
                                   "  do { break; } while (value);\n"
                                   "}\n"
                                   "void continue_while(int value) {\n"
                                   "  while (value) { continue; }\n"
                                   "}\n"
                                   "void continue_do(int value) {\n"
                                   "  do { continue; } while (value);\n"
                                   "}\n"
                                   "void continue_for(int value) {\n"
                                   "  for (; value; value = value - 1) { continue; }\n"
                                   "}\n"
                                   "void continue_for_no_iteration(int value) {\n"
                                   "  for (; value;) { continue; }\n"
                                   "}\n"
                                   "void nested_continue(int outer, int inner) {\n"
                                   "  while (outer) {\n"
                                   "    while (inner) { continue; }\n"
                                   "    continue;\n"
                                   "  }\n"
                                   "}\n"
                                   "void nested_break(int outer, int inner) {\n"
                                   "  while (outer) {\n"
                                   "    while (inner) { break; }\n"
                                   "    break;\n"
                                   "  }\n"
                                   "}\n";
    static const char wide_for_text[] = "void for_wide(void) { for (; 1LL;) {} }\n";
    static const char terminal_wide_for_iteration_text[] =
        "void terminal_for_wide(long long *value) {\n"
        "  for (; 1; *value) return;\n"
        "}\n";
    static const char declaration_for_text[] = "void declaration_for(void) {\n"
                                               "  for (int i = 0; i < 1; i = i + 1) {}\n"
                                               "}\n"
                                               "int nested_declaration(int value) {\n"
                                               "  if (value) {\n"
                                               "    int copy = value;\n"
                                               "    return copy;\n"
                                               "  } else {\n"
                                               "    int zero = 0;\n"
                                               "    return zero;\n"
                                               "  }\n"
                                               "}\n"
                                               "int unreachable_declaration(void) {\n"
                                               "  return 0;\n"
                                               "  int value;\n"
                                               "}\n"
                                               "void loop_declarations(int value) {\n"
                                               "  while (value) { int in_while; break; }\n"
                                               "  do { int in_do; break; } while (value);\n"
                                               "  for (; value;) { int in_for; break; }\n"
                                               "}\n";
    static const char wide_declaration_for_text[] =
        "void wide_declaration_for(void) {\n"
        "  for (long long i = 0LL;;) { (void)i; break; }\n"
        "}\n";
    static const char unreachable_wide_declaration_text[] =
        "int unreachable_wide_declaration(void) {\n"
        "  return 0;\n"
        "  long long value;\n"
        "}\n";
    static const char wide_logical_not_text[] = "int wide_logical_not(void) { return !1LL; }\n";
    static const char external_inline_text[] = "inline int external_inline(void) { return 1; }\n";
    static const char external_definition_inline_text[] =
        "int external_definition_inline(void);\n"
        "inline int external_definition_inline(void) { return 7; }\n"
        "int declaration_only(void);\n";
    static const char external_object_text[] =
        "extern unsigned int external_clock;\n"
        "unsigned int read_external_clock(void) { return external_clock; }\n";
    static const char layout_text[] = "typedef struct {\n"
                                      "  unsigned char tag;\n"
                                      "  unsigned low : 3;\n"
                                      "  unsigned high : 5;\n"
                                      "  unsigned value;\n"
                                      "} const_record_t;\n"
                                      "typedef struct { int count; int *pointer; } holder_t;\n"
                                      "typedef struct { unsigned value : 3; } masked_t;\n"
                                      "static const unsigned const_word = 0xa1b2c3d4u;\n"
                                      "const char const_text[4] = \"xy\";\n"
                                      "static const const_record_t const_record = {\n"
                                      "    0x5a, 5u, 17u, 0x11223344u};\n"
                                      "static int local_data = 7;\n"
                                      "static int local_zero;\n"
                                      "static masked_t masked_zero = {8u};\n"
                                      "char *literal_pointer = \"hi\";\n"
                                      "static int *data_pointer = &local_data;\n"
                                      "static int *zero_pointer = &local_zero;\n"
                                      "holder_t holder = {9, &local_data};\n"
                                      "static int array_data[3] = {1, 2, 3};\n"
                                      "static int *array_second = &array_data[1];\n"
                                      "static int *array_offset = array_data + 2;\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t function_unit;
    ctool_c_translation_unit_t external_object_unit;
    ctool_c_translation_unit_t unsupported_function_unit;
    ctool_c_translation_unit_t selection_edge_unit;
    ctool_c_translation_unit_t while_unit;
    ctool_c_translation_unit_t wide_while_unit;
    ctool_c_translation_unit_t do_unit;
    ctool_c_translation_unit_t wide_do_unit;
    ctool_c_translation_unit_t for_unit;
    ctool_c_translation_unit_t wide_for_unit;
    ctool_c_translation_unit_t terminal_wide_for_iteration_unit;
    ctool_c_translation_unit_t declaration_for_unit;
    ctool_c_translation_unit_t wide_declaration_for_unit;
    ctool_c_translation_unit_t unreachable_wide_declaration_unit;
    ctool_c_translation_unit_t nonvoid_selection_fallthrough_unit;
    ctool_c_translation_unit_t wide_selection_unit;
    ctool_c_translation_unit_t wide_logical_not_unit;
    ctool_c_translation_unit_t external_inline_unit;
    ctool_c_translation_unit_t external_definition_inline_unit;
    ctool_c_translation_unit_t layout_unit;
    ctool_c_translation_unit_t invalid_unit;
    ctool_c_binding_t *invalid_inline_bindings = NULL;
    ctool_c_object_definition_t *invalid_definitions = NULL;
    ctool_c_initializer_t *invalid_initializers = NULL;
    ctool_c_block_binding_t *invalid_block_bindings = NULL;
    ctool_c_binding_t *invalid_bindings = NULL;
    ctool_c_initializer_t *invalid_layout_initializers = NULL;
    ctool_c_initializer_element_t *invalid_elements = NULL;
    ctool_c_statement_t *lexical_declaration_statements = NULL;
    ctool_c_statement_t *unreachable_statements = NULL;
    ctool_c_statement_t *loop_control_statements = NULL;
    ctool_c_expression_t *unsupported_expressions = NULL;
    ctool_c_expression_t invalid_expression;
    unit_snapshot_t snapshot;
    unit_snapshot_t function_snapshot;
    unit_snapshot_t external_object_snapshot;
    unit_snapshot_t selection_edge_snapshot;
    unit_snapshot_t while_snapshot;
    unit_snapshot_t do_snapshot;
    unit_snapshot_t for_snapshot;
    unit_snapshot_t declaration_for_snapshot;
    unit_snapshot_t layout_snapshot;
    ctool_u8 *expected_object = NULL;
    ctool_u32 expected_object_size = 0u;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_bytes_t layout_bytes;
    ctool_u8 *function_object = NULL;
    ctool_u32 function_object_size = 0u;
    ctool_u8 *while_object = NULL;
    ctool_u32 while_object_size = 0u;
    ctool_u8 *do_object = NULL;
    ctool_u32 do_object_size = 0u;
    ctool_u8 *for_object = NULL;
    ctool_u32 for_object_size = 0u;
    ctool_u8 *declaration_for_object = NULL;
    ctool_u32 declaration_for_object_size = 0u;
    ctool_u8 *external_definition_inline_object = NULL;
    ctool_u32 external_definition_inline_object_size = 0u;
    ctool_status_t status;
    size_t invalid_binding_bytes;
    size_t invalid_definition_bytes;
    size_t invalid_initializer_bytes;
    size_t invalid_layout_initializer_bytes;
    size_t invalid_element_bytes;
    ctool_u32 diagnostic_count;
    ctool_u32 definition_index;
    ctool_u32 inline_declaration_binding = CTOOL_C_AST_NONE;
    ctool_u32 duplicate_initializer = CTOOL_C_AST_NONE;
    ctool_u32 initializer_index;
    ctool_u32 expression_index;
    ctool_u32 statement_index;
    ctool_u32 masked_child = CTOOL_C_AST_NONE;
    ctool_u32 masked_edge = CTOOL_C_AST_NONE;
    ctool_u32 masked_initializer = CTOOL_C_AST_NONE;
    ctool_u32 wrong_child_type = CTOOL_C_TYPE_NONE;
    ctool_u32 unreachable_statement = CTOOL_C_AST_NONE;
    char *do_text = NULL;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&function_unit, 0, sizeof(function_unit));
    (void)memset(&external_object_unit, 0, sizeof(external_object_unit));
    (void)memset(&unsupported_function_unit, 0, sizeof(unsupported_function_unit));
    (void)memset(&selection_edge_unit, 0, sizeof(selection_edge_unit));
    (void)memset(&while_unit, 0, sizeof(while_unit));
    (void)memset(&wide_while_unit, 0, sizeof(wide_while_unit));
    (void)memset(&do_unit, 0, sizeof(do_unit));
    (void)memset(&wide_do_unit, 0, sizeof(wide_do_unit));
    (void)memset(&for_unit, 0, sizeof(for_unit));
    (void)memset(&wide_for_unit, 0, sizeof(wide_for_unit));
    (void)memset(&terminal_wide_for_iteration_unit, 0, sizeof(terminal_wide_for_iteration_unit));
    (void)memset(&declaration_for_unit, 0, sizeof(declaration_for_unit));
    (void)memset(&wide_declaration_for_unit, 0, sizeof(wide_declaration_for_unit));
    (void)memset(&unreachable_wide_declaration_unit, 0, sizeof(unreachable_wide_declaration_unit));
    (void)memset(&nonvoid_selection_fallthrough_unit, 0,
                 sizeof(nonvoid_selection_fallthrough_unit));
    (void)memset(&wide_selection_unit, 0, sizeof(wide_selection_unit));
    (void)memset(&wide_logical_not_unit, 0, sizeof(wide_logical_not_unit));
    (void)memset(&external_inline_unit, 0, sizeof(external_inline_unit));
    (void)memset(&external_definition_inline_unit, 0, sizeof(external_definition_inline_unit));
    (void)memset(&layout_unit, 0, sizeof(layout_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    (void)memset(&function_snapshot, 0, sizeof(function_snapshot));
    (void)memset(&external_object_snapshot, 0, sizeof(external_object_snapshot));
    (void)memset(&selection_edge_snapshot, 0, sizeof(selection_edge_snapshot));
    (void)memset(&while_snapshot, 0, sizeof(while_snapshot));
    (void)memset(&do_snapshot, 0, sizeof(do_snapshot));
    (void)memset(&for_snapshot, 0, sizeof(for_snapshot));
    (void)memset(&declaration_for_snapshot, 0, sizeof(declaration_for_snapshot));
    (void)memset(&layout_snapshot, 0, sizeof(layout_snapshot));
    (void)memset(&invalid_expression, 0, sizeof(invalid_expression));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job)) {
        goto cleanup;
    }
    if (!obj_test_parse_source(job, "/static-data.c", source_text, &unit) ||
        unit.object_definition_count == 0u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "static-data: source setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first static object") || bytes.size == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "first static emission contract differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "static object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "second static object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "static emission is not deterministic\n");
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, limited);
    if (!obj_test_check_status(status, CTOOL_ERR_LIMIT, "limited static object") ||
        ctool_buffer_view(limited).size != 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        !obj_test_expect_new_diagnostic(job, diagnostic_count, CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited static object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        ctool_buffer_view(first).size != expected_object_size ||
        memcmp(ctool_buffer_view(first).data, expected_object, (size_t)expected_object_size) != 0) {
        (void)fprintf(stderr, "limited emission recovery contract differs\n");
        goto cleanup;
    }

    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "second output rewind failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "post-limit static object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "emission did not recover after a limit\n");
        goto cleanup;
    }

    if (unit.object_definition_count == 0u || unit.initializer_count == 0u ||
        sizeof(*invalid_definitions) > SIZE_MAX / (size_t)unit.object_definition_count ||
        sizeof(*invalid_initializers) > SIZE_MAX / (size_t)unit.initializer_count) {
        (void)fprintf(stderr, "invalid-unit fixtures require parsed records\n");
        goto cleanup;
    }

    invalid_definition_bytes = (size_t)unit.object_definition_count * sizeof(*invalid_definitions);
    invalid_initializer_bytes = (size_t)unit.initializer_count * sizeof(*invalid_initializers);
    invalid_definitions = (ctool_c_object_definition_t *)calloc(
        1u, invalid_definition_bytes < sizeof(*invalid_definitions) ? sizeof(*invalid_definitions)
                                                                    : invalid_definition_bytes);
    if (invalid_definitions == NULL) {
        (void)fprintf(stderr, "invalid-unit fixture allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(invalid_definitions, unit.object_definitions, invalid_definition_bytes);
    invalid_definitions[0].binding = unit.binding_count;
    invalid_unit = unit;
    invalid_unit.object_definitions = invalid_definitions;
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &invalid_unit, second);
    if (!obj_test_check_status(status, CTOOL_ERR_INPUT, "invalid frozen unit") ||
        ctool_buffer_view(second).size != 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        !obj_test_expect_new_diagnostic(job, diagnostic_count, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
                                        "CupidC object emission received an invalid "
                                        "translation unit",
                                        "invalid frozen unit") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "invalid frozen-unit contract differs\n");
        goto cleanup;
    }

    (void)memcpy(invalid_definitions, unit.object_definitions, invalid_definition_bytes);
    invalid_definitions[0].initializer = unit.initializer_count;
    invalid_unit = unit;
    invalid_unit.object_definitions = invalid_definitions;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid initializer root") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    invalid_initializers = (ctool_c_initializer_t *)calloc(1u, invalid_initializer_bytes <
                                                                       sizeof(*invalid_initializers)
                                                                   ? sizeof(*invalid_initializers)
                                                                   : invalid_initializer_bytes);
    if (invalid_initializers == NULL) {
        (void)fprintf(stderr, "invalid-initializer fixture allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, unit.initializers, invalid_initializer_bytes);
    invalid_initializers[0].kind = CTOOL_C_INITIALIZER_EXPRESSION;
    invalid_initializers[0].expression = 0u;
    invalid_initializers[0].integer_bits = 0u;
    invalid_initializers[0].string_bytes.data = (const ctool_u8 *)0;
    invalid_initializers[0].string_bytes.size = 0u;
    invalid_initializers[0].address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
    invalid_initializers[0].address_reference = CTOOL_C_AST_NONE;
    invalid_initializers[0].address_addend = 0;
    invalid_initializers[0].first_element = 0u;
    invalid_initializers[0].element_count = 1u;
    invalid_expression.kind = CTOOL_C_EXPRESSION_INTEGER_CONSTANT;
    invalid_expression.type = invalid_initializers[0].type;
    invalid_unit = unit;
    invalid_unit.initializers = invalid_initializers;
    invalid_unit.expressions = &invalid_expression;
    invalid_unit.expression_count = 1u;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid static expression initializer payload") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_initializers, unit.initializers, invalid_initializer_bytes);
    invalid_initializers[0].kind = CTOOL_C_INITIALIZER_EXPRESSION;
    invalid_initializers[0].expression = 0u;
    invalid_expression.kind = CTOOL_C_EXPRESSION_INTEGER_CONSTANT;
    invalid_expression.type = unit.graph.type_count;
    invalid_unit = unit;
    invalid_unit.initializers = invalid_initializers;
    invalid_unit.expressions = &invalid_expression;
    invalid_unit.expression_count = 1u;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid runtime initializer expression type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_initializers, unit.initializers, invalid_initializer_bytes);
    invalid_initializers[0].type = unit.graph.type_count;
    invalid_unit = unit;
    invalid_unit.initializers = invalid_initializers;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid initializer type") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_initializers, unit.initializers, invalid_initializer_bytes);
    invalid_initializers[0].kind = CTOOL_C_INITIALIZER_EXPRESSION;
    invalid_initializers[0].expression = 0u;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid runtime initializer reference") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_initializers, unit.initializers, invalid_initializer_bytes);
    for (initializer_index = 0u; initializer_index < unit.initializer_count; initializer_index++) {
        if (invalid_initializers[initializer_index].kind == CTOOL_C_INITIALIZER_ADDRESS &&
            invalid_initializers[initializer_index].address_kind ==
                CTOOL_C_INITIALIZER_ADDRESS_BINDING) {
            break;
        }
    }
    if (initializer_index == unit.initializer_count) {
        (void)fprintf(stderr, "binding-address fixture is absent\n");
        goto cleanup;
    }
    invalid_initializers[initializer_index].address_reference = unit.binding_count;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid address binding") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    invalid_binding_bytes = (size_t)unit.binding_count * sizeof(*invalid_bindings);
    invalid_bindings = (ctool_c_binding_t *)calloc(
        1u, invalid_binding_bytes < sizeof(*invalid_bindings) ? sizeof(*invalid_bindings)
                                                              : invalid_binding_bytes);
    if (invalid_bindings == NULL) {
        (void)fprintf(stderr, "invalid-binding fixture allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(invalid_bindings, unit.bindings, invalid_binding_bytes);
    invalid_bindings[unit.object_definitions[0].binding].minimum_alignment = 6u;
    invalid_unit = unit;
    invalid_unit.bindings = invalid_bindings;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid object alignment") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    if (!obj_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "nonempty object output") ||
        ctool_buffer_view(first).size != expected_object_size ||
        memcmp(ctool_buffer_view(first).data, expected_object, (size_t)expected_object_size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "nonempty output precondition differs\n");
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, (const ctool_c_translation_unit_t *)0, second);
    if (!obj_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "null frozen unit") ||
        ctool_buffer_view(second).size != 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "null unit precondition differs\n");
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, (ctool_buffer_t *)0);
    if (!obj_test_check_status(status, CTOOL_ERR_INVALID_ARGUMENT, "null output") ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count) {
        (void)fprintf(stderr, "null output precondition differs\n");
        goto cleanup;
    }

    if (!obj_test_parse_source(job, "/function-definition.c", function_text, &function_unit) ||
        function_unit.function_definition_count != 18u ||
        function_unit.object_definition_count == 0u || function_unit.block_binding_count == 0u ||
        !obj_test_take_unit_snapshot(&function_unit, &function_snapshot)) {
        (void)fprintf(stderr, "function object fixture differs\n");
        goto cleanup;
    }
    free(invalid_initializers);
    invalid_initializers = NULL;
    invalid_block_bindings = (ctool_c_block_binding_t *)malloc(
        (size_t)function_unit.block_binding_count * sizeof(*invalid_block_bindings));
    if (invalid_block_bindings == NULL || function_unit.block_binding_count < 2u ||
        function_unit.block_bindings[0].initializer == CTOOL_C_AST_NONE ||
        function_unit.block_bindings[1].initializer == CTOOL_C_AST_NONE) {
        goto cleanup;
    }
    (void)memcpy(invalid_block_bindings, function_unit.block_bindings,
                 (size_t)function_unit.block_binding_count * sizeof(*invalid_block_bindings));
    invalid_block_bindings[1].initializer = invalid_block_bindings[0].initializer;
    invalid_unit = function_unit;
    invalid_unit.block_bindings = invalid_block_bindings;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "duplicate local initializer owner") ||
        obj_test_unit_snapshot_matches(&function_snapshot, &function_unit) == 0) {
        goto cleanup;
    }
    invalid_initializers = (ctool_c_initializer_t *)malloc((size_t)function_unit.initializer_count *
                                                           sizeof(*invalid_initializers));
    if (invalid_initializers == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, function_unit.initializers,
                 (size_t)function_unit.initializer_count * sizeof(*invalid_initializers));
    initializer_index = function_unit.object_definitions[0].initializer;
    definition_index = function_unit.block_bindings[0].initializer;
    if (initializer_index >= function_unit.initializer_count ||
        definition_index >= function_unit.initializer_count ||
        function_unit.initializers[definition_index].kind != CTOOL_C_INITIALIZER_EXPRESSION) {
        goto cleanup;
    }
    invalid_initializers[definition_index].first_element = 0u;
    invalid_initializers[definition_index].element_count = 1u;
    invalid_unit = function_unit;
    invalid_unit.initializers = invalid_initializers;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid expression initializer payload") ||
        obj_test_unit_snapshot_matches(&function_snapshot, &function_unit) == 0) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, function_unit.initializers,
                 (size_t)function_unit.initializer_count * sizeof(*invalid_initializers));
    for (definition_index = 0u; definition_index < function_unit.block_binding_count;
         definition_index++) {
        ctool_u32 candidate = function_unit.block_bindings[definition_index].initializer;
        if (candidate < function_unit.initializer_count &&
            function_unit.initializers[candidate].kind == CTOOL_C_INITIALIZER_EXPRESSION &&
            function_unit.initializers[candidate].type ==
                invalid_initializers[initializer_index].type) {
            break;
        }
    }
    if (definition_index == function_unit.block_binding_count) {
        (void)fprintf(stderr, "matching runtime initializer fixture is absent\n");
        goto cleanup;
    }
    definition_index = function_unit.block_bindings[definition_index].initializer;
    invalid_initializers[initializer_index].kind = CTOOL_C_INITIALIZER_EXPRESSION;
    invalid_initializers[initializer_index].expression =
        function_unit.initializers[definition_index].expression;
    invalid_initializers[initializer_index].integer_bits = 0u;
    invalid_initializers[initializer_index].string_bytes.data = (const ctool_u8 *)0;
    invalid_initializers[initializer_index].string_bytes.size = 0u;
    invalid_initializers[initializer_index].address_kind = CTOOL_C_INITIALIZER_ADDRESS_NONE;
    invalid_initializers[initializer_index].address_reference = CTOOL_C_AST_NONE;
    invalid_initializers[initializer_index].address_addend = 0;
    invalid_initializers[initializer_index].first_element = CTOOL_C_AST_NONE;
    invalid_initializers[initializer_index].element_count = 0u;
    invalid_unit = function_unit;
    invalid_unit.initializers = invalid_initializers;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_EMIT_DIAG_INITIALIZER,
                                        "CupidC object emission requires static initializer values",
                                        "static runtime initializer boundary") ||
        obj_test_unit_snapshot_matches(&function_snapshot, &function_unit) == 0) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &function_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first function object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0 ||
        obj_test_unit_snapshot_matches(&function_snapshot, &function_unit) == 0) {
        (void)fprintf(stderr, "first function emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    function_object_size = bytes.size;
    function_object = (ctool_u8 *)malloc((size_t)function_object_size);
    if (function_object == NULL) {
        (void)fprintf(stderr, "function object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(function_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "function output rewind failed\n");
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &function_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat function object") ||
        bytes.size != function_object_size ||
        memcmp(bytes.data, function_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&function_snapshot, &function_unit) == 0) {
        (void)fprintf(stderr, "function emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/function-definition.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read function object") ||
        !validate_function_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/external-object-load.c", external_object_text,
                               &external_object_unit) ||
        !obj_test_take_unit_snapshot(&external_object_unit, &external_object_snapshot)) {
        (void)fprintf(stderr, "isolated external object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &external_object_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "isolated external object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&external_object_snapshot, &external_object_unit) == 0) {
        (void)fprintf(stderr, "isolated external object emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/external-object-load.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read isolated external object") ||
        !validate_external_object_load(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!check_integer_emission(job, second)) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-while.c", while_text, &while_unit) ||
        !obj_test_take_unit_snapshot(&while_unit, &while_snapshot)) {
        (void)fprintf(stderr, "while object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &while_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first while object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&while_snapshot, &while_unit) == 0) {
        (void)fprintf(stderr, "first while emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    while_object_size = bytes.size;
    while_object = (ctool_u8 *)malloc((size_t)while_object_size);
    if (while_object == NULL) {
        (void)fprintf(stderr, "while object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(while_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &while_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat while object") ||
        bytes.size != while_object_size ||
        memcmp(bytes.data, while_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&while_snapshot, &while_unit) == 0) {
        (void)fprintf(stderr, "while emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-while.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read while object") ||
        !validate_while_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    do_text = obj_test_make_do_fixture();
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK || do_text == NULL ||
        !obj_test_parse_source(job, "/active-do.c", do_text, &do_unit) ||
        !obj_test_take_unit_snapshot(&do_unit, &do_snapshot)) {
        (void)fprintf(stderr, "do object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &do_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first do object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&do_snapshot, &do_unit) == 0) {
        (void)fprintf(stderr, "first do emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    do_object_size = bytes.size;
    do_object = (ctool_u8 *)malloc((size_t)do_object_size);
    if (do_object == NULL) {
        (void)fprintf(stderr, "do object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(do_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &do_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat do object") ||
        bytes.size != do_object_size || memcmp(bytes.data, do_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&do_snapshot, &do_unit) == 0) {
        (void)fprintf(stderr, "do emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-do.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read do object") ||
        !validate_do_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/active-for.c", for_text, &for_unit) ||
        !obj_test_take_unit_snapshot(&for_unit, &for_snapshot)) {
        (void)fprintf(stderr, "for object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &for_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first for object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&for_snapshot, &for_unit) == 0) {
        (void)fprintf(stderr, "first for emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    for_object_size = bytes.size;
    for_object = (ctool_u8 *)malloc((size_t)for_object_size);
    if (for_object == NULL) {
        (void)fprintf(stderr, "for object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(for_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &for_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat for object") ||
        bytes.size != for_object_size || memcmp(bytes.data, for_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&for_snapshot, &for_unit) == 0) {
        (void)fprintf(stderr, "for emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-for.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read for object") ||
        !validate_for_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/declaration-for.c", declaration_for_text,
                               &declaration_for_unit) ||
        !obj_test_take_unit_snapshot(&declaration_for_unit, &declaration_for_snapshot)) {
        (void)fprintf(stderr, "declaration for object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &declaration_for_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "first declaration for object") ||
        bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&declaration_for_snapshot, &declaration_for_unit) == 0) {
        (void)fprintf(stderr, "first declaration for emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    declaration_for_object_size = bytes.size;
    declaration_for_object = (ctool_u8 *)malloc((size_t)declaration_for_object_size);
    if (declaration_for_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(declaration_for_object, bytes.data, (size_t)bytes.size);
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &declaration_for_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat declaration for object") ||
        bytes.size != declaration_for_object_size ||
        memcmp(bytes.data, declaration_for_object, (size_t)bytes.size) != 0 ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&declaration_for_snapshot, &declaration_for_unit) == 0) {
        (void)fprintf(stderr, "declaration for emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/declaration-for.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read declaration for object") ||
        !validate_declaration_for_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    lexical_declaration_statements = (ctool_c_statement_t *)malloc(
        (size_t)declaration_for_unit.statement_count * sizeof(*lexical_declaration_statements));
    if (lexical_declaration_statements == NULL) {
        goto cleanup;
    }
    (void)memcpy(lexical_declaration_statements, declaration_for_unit.statements,
                 (size_t)declaration_for_unit.statement_count *
                     sizeof(*lexical_declaration_statements));
    for (statement_index = 0u; statement_index < declaration_for_unit.statement_count;
         statement_index++) {
        if (lexical_declaration_statements[statement_index].kind == CTOOL_C_STATEMENT_DECLARATION &&
            lexical_declaration_statements[statement_index].first_block_binding == 2u) {
            lexical_declaration_statements[statement_index].first_block_binding = 1u;
            break;
        }
    }
    invalid_unit = declaration_for_unit;
    invalid_unit.statements = lexical_declaration_statements;
    if (statement_index == declaration_for_unit.statement_count ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "overlapping nested declaration bindings object") ||
        obj_test_unit_snapshot_matches(&declaration_for_snapshot, &declaration_for_unit) == 0) {
        goto cleanup;
    }
    loop_control_statements = (ctool_c_statement_t *)malloc((size_t)for_unit.statement_count *
                                                            sizeof(*loop_control_statements));
    if (loop_control_statements == NULL) {
        goto cleanup;
    }
    (void)memcpy(loop_control_statements, for_unit.statements,
                 (size_t)for_unit.statement_count * sizeof(*loop_control_statements));
    for (definition_index = 0u; definition_index < for_unit.statement_count; definition_index++) {
        if (loop_control_statements[definition_index].kind == CTOOL_C_STATEMENT_BREAK) {
            break;
        }
    }
    if (definition_index == for_unit.statement_count) {
        goto cleanup;
    }
    loop_control_statements[definition_index].expression = 0u;
    invalid_unit = for_unit;
    invalid_unit.statements = loop_control_statements;
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "break statement with expression payload object") ||
        obj_test_unit_snapshot_matches(&for_snapshot, &for_unit) == 0) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/selection-edges.c", selection_edge_text,
                               &selection_edge_unit) ||
        !obj_test_take_unit_snapshot(&selection_edge_unit, &selection_edge_snapshot)) {
        (void)fprintf(stderr, "selection edge object setup failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &selection_edge_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "selection edge object") || bytes.size == 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_unit_snapshot_matches(&selection_edge_snapshot, &selection_edge_unit) == 0) {
        (void)fprintf(stderr, "selection edge emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/selection-edges.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read selection edge object") ||
        !validate_selection_edge_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (selection_edge_unit.function_definition_count != 2u ||
        selection_edge_unit.function_definitions[0].body >= selection_edge_unit.statement_count) {
        goto cleanup;
    }
    {
        const ctool_c_statement_t *body =
            &selection_edge_unit.statements[selection_edge_unit.function_definitions[0].body];
        if (body->kind != CTOOL_C_STATEMENT_COMPOUND || body->child_count != 2u ||
            body->first_child > selection_edge_unit.statement_child_count ||
            body->child_count > selection_edge_unit.statement_child_count - body->first_child) {
            goto cleanup;
        }
        unreachable_statement = selection_edge_unit.statement_children[body->first_child + 1u];
    }
    unreachable_statements = (ctool_c_statement_t *)malloc(
        (size_t)selection_edge_unit.statement_count * sizeof(*unreachable_statements));
    if (unreachable_statements == NULL ||
        unreachable_statement >= selection_edge_unit.statement_count ||
        selection_edge_unit.statements[unreachable_statement].kind != CTOOL_C_STATEMENT_IF) {
        goto cleanup;
    }
    (void)memcpy(unreachable_statements, selection_edge_unit.statements,
                 (size_t)selection_edge_unit.statement_count * sizeof(*unreachable_statements));
    unreachable_statements[unreachable_statement].condition = selection_edge_unit.expression_count;
    invalid_unit = selection_edge_unit;
    invalid_unit.statements = unreachable_statements;
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid unreachable selection condition object") ||
        obj_test_unit_snapshot_matches(&selection_edge_snapshot, &selection_edge_unit) == 0) {
        goto cleanup;
    }
    if (!check_assignment_emission(job, second)) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/unsupported-function.c", unsupported_function_text,
                               &unsupported_function_unit) ||
        unsupported_function_unit.expression_count == 0u) {
        goto cleanup;
    }
    unsupported_expressions = (ctool_c_expression_t *)malloc(
        (size_t)unsupported_function_unit.expression_count * sizeof(*unsupported_expressions));
    if (unsupported_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(unsupported_expressions, unsupported_function_unit.expressions,
                 (size_t)unsupported_function_unit.expression_count *
                     sizeof(*unsupported_expressions));
    for (expression_index = 0u; expression_index < unsupported_function_unit.expression_count;
         expression_index++) {
        if (unsupported_expressions[expression_index].kind == CTOOL_C_EXPRESSION_INTEGER_CONSTANT) {
            unsupported_expressions[expression_index].kind = (ctool_c_expression_kind_t)0;
            break;
        }
    }
    if (expression_index == unsupported_function_unit.expression_count) {
        goto cleanup;
    }
    unsupported_function_unit.expressions = unsupported_expressions;
    if (!obj_test_expect_object_failure(job, &unsupported_function_unit, second,
                                        CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_IR_DIAG_UNSUPPORTED_EXPRESSION,
                                        "CupidC IR lowering does not yet support this expression",
                                        "unsupported function expression") ||
        !obj_test_parse_source(job, "/external-definition-inline.c",
                               external_definition_inline_text, &external_definition_inline_unit) ||
        !obj_test_expect_object_success_preserves_unit(
            job, &external_definition_inline_unit, second, "external-definition inline object")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(second);
    external_definition_inline_object_size = bytes.size;
    external_definition_inline_object =
        (ctool_u8 *)malloc((size_t)external_definition_inline_object_size);
    if (external_definition_inline_object == NULL) {
        (void)fprintf(stderr, "external-definition inline object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(external_definition_inline_object, bytes.data, (size_t)bytes.size);
    object_source.path.text = ctool_string("/external-definition-inline.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read external-definition inline object") ||
        !validate_external_definition_inline_object(&external_definition_inline_unit, &object)) {
        (void)fprintf(stderr, "external-definition inline object metadata differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (obj_test_copy_array(external_definition_inline_unit.bindings,
                            external_definition_inline_unit.binding_count,
                            sizeof(*external_definition_inline_unit.bindings),
                            (void **)&invalid_inline_bindings) == 0) {
        (void)fprintf(stderr, "external-definition inline invalid binding copy failed\n");
        goto cleanup;
    }
    invalid_unit = external_definition_inline_unit;
    invalid_unit.bindings = invalid_inline_bindings;
    inline_declaration_binding = external_definition_inline_unit.function_definitions[0].binding;
    invalid_inline_bindings[inline_declaration_binding].function_declaration_flags =
        CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION;
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "external-definition inline metadata without inline")) {
        goto cleanup;
    }
    (void)memcpy(invalid_inline_bindings, external_definition_inline_unit.bindings,
                 (size_t)external_definition_inline_unit.binding_count *
                     sizeof(*invalid_inline_bindings));
    inline_declaration_binding = CTOOL_C_AST_NONE;
    for (definition_index = 0u; definition_index < external_definition_inline_unit.binding_count;
         definition_index++) {
        if (obj_test_string_equal(external_definition_inline_unit.bindings[definition_index].name,
                                  "declaration_only") != 0) {
            inline_declaration_binding = definition_index;
            break;
        }
    }
    if (inline_declaration_binding == CTOOL_C_AST_NONE) {
        goto cleanup;
    }
    invalid_inline_bindings[inline_declaration_binding].function_declaration_flags =
        CTOOL_C_FUNCTION_DECL_INLINE;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "external inline declaration metadata without a definition")) {
        goto cleanup;
    }
    (void)memcpy(invalid_inline_bindings, external_definition_inline_unit.bindings,
                 (size_t)external_definition_inline_unit.binding_count *
                     sizeof(*invalid_inline_bindings));
    invalid_inline_bindings[inline_declaration_binding].function_declaration_flags =
        CTOOL_C_FUNCTION_DECL_INLINE | CTOOL_C_FUNCTION_DECL_EXTERNAL_DEFINITION;
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "external-definition metadata without a definition") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &external_definition_inline_unit, second,
            "external-definition inline object recovery")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(second);
    if (bytes.size != external_definition_inline_object_size ||
        memcmp(bytes.data, external_definition_inline_object, (size_t)bytes.size) != 0) {
        (void)fprintf(stderr, "external-definition inline emission is not "
                              "deterministic\n");
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-selection.c", wide_selection_text,
                               &wide_selection_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_selection_unit, second,
                                                       "wide selection condition object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-while.c", wide_while_text, &wide_while_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_while_unit, second,
                                                       "wide while condition object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-do.c", wide_do_text, &wide_do_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_do_unit, second,
                                                       "wide do condition object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-for.c", wide_for_text, &wide_for_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_for_unit, second,
                                                       "wide for condition object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/terminal-wide-for-iteration.c",
                               terminal_wide_for_iteration_text,
                               &terminal_wide_for_iteration_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &terminal_wide_for_iteration_unit,
                                                       second,
                                                       "unreachable wide for iteration object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-declaration-for.c", wide_declaration_for_text,
                               &wide_declaration_for_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_declaration_for_unit, second,
                                                       "wide declaration for initializer object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/unreachable-wide-declaration.c",
                               unreachable_wide_declaration_text,
                               &unreachable_wide_declaration_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &unreachable_wide_declaration_unit,
                                                       second,
                                                       "unreachable wide declaration object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/nonvoid-selection-fallthrough.c",
                               nonvoid_selection_fallthrough_text,
                               &nonvoid_selection_fallthrough_unit) ||
        !obj_test_expect_object_failure(job, &nonvoid_selection_fallthrough_unit, second,
                                        CTOOL_ERR_UNSUPPORTED,
                                        CTOOL_C_IR_DIAG_UNSUPPORTED_STATEMENT,
                                        "CupidC IR lowering does not yet support this statement",
                                        "nonvoid selection fallthrough object") ||
        !obj_test_parse_source(job, "/wide-logical-not.c", wide_logical_not_text,
                               &wide_logical_not_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_logical_not_unit, second,
                                                       "wide logical-not object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/external-inline.c", external_inline_text,
                               &external_inline_unit) ||
        !obj_test_expect_object_failure(
            job, &external_inline_unit, second, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_EXTERNAL_INLINE,
            "CupidC IR lowering does not yet emit a pure external inline "
            "definition",
            "pure external inline object") ||
        !obj_test_expect_object_failure(job, &function_unit, limited, CTOOL_ERR_LIMIT,
                                        CTOOL_C_EMIT_DIAG_LIMIT, NULL, "limited function object")) {
        goto cleanup;
    }

    object_source.path.text = ctool_string("/static-data.o");
    object_source.contents = ctool_buffer_view(first);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read static object") ||
        validate_object(&unit, &object) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    if (!obj_test_parse_source(job, "/source-derived-static-layout.c", layout_text, &layout_unit) ||
        layout_unit.object_definition_count != 13u ||
        !obj_test_take_unit_snapshot(&layout_unit, &layout_snapshot)) {
        (void)fprintf(stderr, "source-derived layout setup failed\n");
        goto cleanup;
    }
    if (ctool_buffer_rewind(first, 0u) != CTOOL_OK || ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "source-derived output rewind failed\n");
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &layout_unit, first);
    layout_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first source-derived object") ||
        layout_bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        (void)fprintf(stderr, "first source-derived emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &layout_unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "second source-derived object") ||
        bytes.size != layout_bytes.size ||
        memcmp(bytes.data, layout_bytes.data, (size_t)layout_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        (void)fprintf(stderr, "source-derived emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/source-derived-static-layout.o");
    object_source.contents = layout_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read source-derived static object") ||
        validate_layout_object(&object) == 0 ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }

    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK) {
        (void)fprintf(stderr, "malformed-layout output rewind failed\n");
        goto cleanup;
    }
    invalid_layout_initializer_bytes =
        (size_t)layout_unit.initializer_count * sizeof(*invalid_layout_initializers);
    invalid_element_bytes =
        (size_t)layout_unit.initializer_element_count * sizeof(*invalid_elements);
    invalid_layout_initializers = (ctool_c_initializer_t *)calloc(
        1u, invalid_layout_initializer_bytes < sizeof(*invalid_layout_initializers)
                ? sizeof(*invalid_layout_initializers)
                : invalid_layout_initializer_bytes);
    invalid_elements = (ctool_c_initializer_element_t *)calloc(
        1u, invalid_element_bytes < sizeof(*invalid_elements) ? sizeof(*invalid_elements)
                                                              : invalid_element_bytes);
    if (invalid_layout_initializers == NULL || invalid_elements == NULL) {
        (void)fprintf(stderr, "malformed-layout fixture allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(invalid_layout_initializers, layout_unit.initializers,
                 invalid_layout_initializer_bytes);
    for (initializer_index = 0u; initializer_index < layout_unit.initializer_count;
         initializer_index++) {
        if (invalid_layout_initializers[initializer_index].kind == CTOOL_C_INITIALIZER_LIST) {
            break;
        }
    }
    if (initializer_index == layout_unit.initializer_count) {
        (void)fprintf(stderr, "list-initializer fixture is absent\n");
        goto cleanup;
    }
    invalid_layout_initializers[initializer_index].first_element =
        layout_unit.initializer_element_count + 1u;
    invalid_unit = layout_unit;
    invalid_unit.initializers = invalid_layout_initializers;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid initializer list slice") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_layout_initializers, layout_unit.initializers,
                 invalid_layout_initializer_bytes);
    for (initializer_index = 0u; initializer_index < layout_unit.initializer_count;
         initializer_index++) {
        if (invalid_layout_initializers[initializer_index].kind == CTOOL_C_INITIALIZER_ADDRESS &&
            invalid_layout_initializers[initializer_index].address_kind ==
                CTOOL_C_INITIALIZER_ADDRESS_STRING) {
            break;
        }
    }
    if (initializer_index == layout_unit.initializer_count) {
        (void)fprintf(stderr, "string-address fixture is absent\n");
        goto cleanup;
    }
    invalid_layout_initializers[initializer_index].string_bytes.data = NULL;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid string address") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    (void)memcpy(invalid_elements, layout_unit.initializer_elements, invalid_element_bytes);
    invalid_elements[0].initializer = layout_unit.initializer_count;
    invalid_unit = layout_unit;
    invalid_unit.initializer_elements = invalid_elements;
    if (!obj_test_expect_object_failure(job, &invalid_unit, second, CTOOL_ERR_INPUT,
                                        CTOOL_C_IR_DIAG_INVALID_UNIT,
                                        "CupidC IR lowering received an invalid translation unit",
                                        "invalid initializer child") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    for (initializer_index = 0u; initializer_index < layout_unit.initializer_count;
         initializer_index++) {
        if (layout_unit.initializers[initializer_index].kind == CTOOL_C_INITIALIZER_LIST &&
            layout_unit.initializers[initializer_index].element_count >= 2u) {
            duplicate_initializer = initializer_index;
            break;
        }
    }
    if (duplicate_initializer >= layout_unit.initializer_count) {
        (void)fprintf(stderr, "duplicate-selector fixture is absent\n");
        goto cleanup;
    }
    (void)memcpy(invalid_elements, layout_unit.initializer_elements, invalid_element_bytes);
    masked_edge = layout_unit.initializers[duplicate_initializer].first_element;
    if (layout_unit.initializer_element_count < 2u ||
        masked_edge > layout_unit.initializer_element_count - 2u) {
        (void)fprintf(stderr, "duplicate-selector edges are absent\n");
        goto cleanup;
    }
    invalid_elements[masked_edge + 1u].subobject = invalid_elements[masked_edge].subobject;
    invalid_unit = layout_unit;
    invalid_unit.initializer_elements = invalid_elements;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "duplicate initializer selector") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    for (definition_index = 0u; definition_index < layout_unit.object_definition_count;
         definition_index++) {
        const ctool_c_object_definition_t *definition =
            &layout_unit.object_definitions[definition_index];
        if (definition->binding < layout_unit.binding_count) {
            const ctool_c_binding_t *binding = &layout_unit.bindings[definition->binding];
            if (obj_test_string_equal(binding->name, "local_data") != 0) {
                wrong_child_type = binding->type;
            } else if (obj_test_string_equal(binding->name, "masked_zero") != 0) {
                masked_initializer = definition->initializer;
            }
        }
    }
    if (masked_initializer >= layout_unit.initializer_count ||
        layout_unit.initializers[masked_initializer].kind != CTOOL_C_INITIALIZER_LIST ||
        layout_unit.initializers[masked_initializer].element_count == 0u) {
        (void)fprintf(stderr, "BSS list fixture is absent\n");
        goto cleanup;
    }
    masked_edge = layout_unit.initializers[masked_initializer].first_element;
    if (masked_edge >= layout_unit.initializer_element_count) {
        (void)fprintf(stderr, "BSS list edge fixture is absent\n");
        goto cleanup;
    }
    masked_child = layout_unit.initializer_elements[masked_edge].initializer;
    if (masked_child >= layout_unit.initializer_count ||
        layout_unit.initializers[masked_child].kind != CTOOL_C_INITIALIZER_INTEGER) {
        (void)fprintf(stderr, "BSS list child fixture is absent\n");
        goto cleanup;
    }
    (void)memcpy(invalid_layout_initializers, layout_unit.initializers,
                 invalid_layout_initializer_bytes);
    invalid_layout_initializers[masked_child].integer_bits = 0u;
    (void)memcpy(invalid_elements, layout_unit.initializer_elements, invalid_element_bytes);
    invalid_elements[masked_edge].subobject = layout_unit.graph.member_count;
    invalid_unit = layout_unit;
    invalid_unit.initializers = invalid_layout_initializers;
    invalid_unit.initializer_elements = invalid_elements;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "invalid BSS initializer subobject") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    if (wrong_child_type >= layout_unit.graph.type_count ||
        wrong_child_type == layout_unit.initializers[masked_child].type) {
        (void)fprintf(stderr, "wrong-child-type fixture is absent\n");
        goto cleanup;
    }
    (void)memcpy(invalid_layout_initializers, layout_unit.initializers,
                 invalid_layout_initializer_bytes);
    invalid_layout_initializers[masked_child].type = wrong_child_type;
    invalid_layout_initializers[masked_child].integer_bits = 0u;
    invalid_unit = layout_unit;
    invalid_unit.initializers = invalid_layout_initializers;
    if (!obj_test_expect_object_failure(
            job, &invalid_unit, second, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_INVALID_UNIT,
            "CupidC object emission received an invalid translation unit",
            "wrong initializer child type") ||
        obj_test_unit_snapshot_matches(&layout_snapshot, &layout_unit) == 0) {
        goto cleanup;
    }

    passed = 1;

cleanup:
    free(unsupported_expressions);
    free(invalid_inline_bindings);
    free(invalid_elements);
    free(invalid_layout_initializers);
    free(invalid_bindings);
    free(invalid_block_bindings);
    free(invalid_initializers);
    free(invalid_definitions);
    free(expected_object);
    free(function_object);
    free(while_object);
    free(do_object);
    free(for_object);
    free(declaration_for_object);
    free(lexical_declaration_statements);
    free(unreachable_statements);
    free(loop_control_statements);
    free(external_definition_inline_object);
    obj_test_dispose_unit_snapshot(&layout_snapshot);
    obj_test_dispose_unit_snapshot(&selection_edge_snapshot);
    obj_test_dispose_unit_snapshot(&while_snapshot);
    obj_test_dispose_unit_snapshot(&do_snapshot);
    obj_test_dispose_unit_snapshot(&for_snapshot);
    obj_test_dispose_unit_snapshot(&declaration_for_snapshot);
    obj_test_dispose_unit_snapshot(&external_object_snapshot);
    obj_test_dispose_unit_snapshot(&function_snapshot);
    obj_test_dispose_unit_snapshot(&snapshot);
    free(do_text);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (second != (ctool_buffer_t *)0) {
        ctool_buffer_close(second);
    }
    if (first != (ctool_buffer_t *)0) {
        ctool_buffer_close(first);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("static-data: ok");
        return 0;
    }
    return 1;
}
