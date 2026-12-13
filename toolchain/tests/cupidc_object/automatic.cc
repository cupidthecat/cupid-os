/**
 * @file automatic.cc
 * @brief Check local storage, structure copies and call alignment.
 *
 * Match stack offsets and argument slots to the caller's frame.
 */

#include "contract.h"
#include "modes.h"
#include "symbolic.h"

static const char void_cast_object_source[] =
    "typedef unsigned int u32;\n"
    "typedef u32 (*callback_t)(u32);\n"
    "extern void sink(void);\n"
    "void discard_values(u32 value, u32 *pointer, callback_t callback) {\n"
    "  (void)value;\n"
    "  (void)pointer;\n"
    "  (void)callback;\n"
    "  (void)sink();\n"
    "}\n";

static int validate_automatic_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_text[] = {
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x10u, 0x8du, 0x45u, 0xf0u, 0x50u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xcau, 0x01u, 0xc8u, 0x50u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u,
        0x89u, 0x08u, 0x51u, 0x58u, 0x8du, 0x45u, 0xf0u, 0x50u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u,
        0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu, 0xcau, 0x01u,
        0xc8u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x83u,
        0xecu, 0x08u, 0x8du, 0x45u, 0xf8u, 0x50u, 0x58u, 0x83u, 0xc0u, 0x04u, 0x50u, 0x8bu, 0x85u,
        0x08u, 0x00u, 0x00u, 0x00u, 0x89u, 0xc1u, 0x58u, 0x89u, 0x08u, 0x51u, 0x58u, 0x8du, 0x45u,
        0xf8u, 0x50u, 0x58u, 0x83u, 0xc0u, 0x04u, 0x50u, 0x58u, 0x8bu, 0x00u, 0x89u, 0xc0u, 0xc9u,
        0xc3u, 0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x04u, 0x8du, 0x45u, 0xfdu, 0x50u, 0xe8u, 0xfcu,
        0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x04u, 0xc9u, 0xc3u, 0x55u, 0x89u, 0xe5u, 0x83u, 0xecu,
        0x0cu, 0x8du, 0x45u, 0xfdu, 0x50u, 0x8du, 0x45u, 0xf4u, 0x50u, 0x59u, 0x5au, 0x83u, 0xecu,
        0x04u, 0x51u, 0x52u, 0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x0cu, 0xc9u, 0xc3u,
        0x55u, 0x89u, 0xe5u, 0x83u, 0xecu, 0x0cu, 0x8du, 0x45u, 0xf4u, 0x50u, 0x8bu, 0x85u, 0x08u,
        0x00u, 0x00u, 0x00u, 0x50u, 0x59u, 0x58u, 0xbau, 0x04u, 0x00u, 0x00u, 0x00u, 0x0fu, 0xafu,
        0xcau, 0x01u, 0xc8u, 0x50u, 0x59u, 0x83u, 0xecu, 0x08u, 0x51u, 0xe8u, 0xfcu, 0xffu, 0xffu,
        0xffu, 0x83u, 0xc4u, 0x0cu, 0xc9u, 0xc3u};
    static const char *const function_names[] = {"automatic_array", "automatic_record",
                                                 "automatic_bytes", "automatic_mixed",
                                                 "automatic_children"};
    static const ctool_u32 function_offsets[] = {0u, 74u, 118u, 138u, 169u};
    static const ctool_u32 function_sizes[] = {74u, 44u, 20u, 31u, 45u};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *consume = obj_test_find_symbol(object, "consume_bytes");
    const ctool_elf32_symbol_t *consume_layout = obj_test_find_symbol(object, "consume_layout");
    const ctool_elf32_symbol_t *consume_child = obj_test_find_symbol(object, "consume_child");
    ctool_u32 cursor = 0u;
    ctool_u32 return_count = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 index;
    if (text == NULL || rel_text == NULL || consume == NULL || consume_layout == NULL ||
        consume_child == NULL || text->contents.data == NULL ||
        text->contents.size != (ctool_u32)sizeof(expected_text) ||
        memcmp(text->contents.data, expected_text, sizeof(expected_text)) != 0 ||
        text->relocation_count != 3u || object->relocation_count != 3u ||
        object->relocations == NULL || object->symbol_count != 9u ||
        !obj_test_symbol_matches(consume, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(consume_layout, 2u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(consume_child, 3u, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_UNDEFINED,
                                 CTOOL_ELF32_NO_SECTION, 0u, 0u)) {
        (void)fprintf(stderr, "automatic object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(function_names) / sizeof(function_names[0]));
         index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, function_names[index]);
        if (!obj_test_symbol_matches(function, index + 4u, CTOOL_ELF32_BIND_GLOBAL,
                                     CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                     text->file_index, function_offsets[index],
                                     function_sizes[index])) {
            (void)fprintf(stderr, "automatic function %s differs\n", function_names[index]);
            return 0;
        }
    }
    if (object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 129u ||
        object->relocations[0].symbol_file_index != consume->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != -4 ||
        object->relocations[1].relocation_section_file_index != rel_text->file_index ||
        object->relocations[1].entry_index != 1u ||
        object->relocations[1].target_section_file_index != text->file_index ||
        object->relocations[1].offset != 160u ||
        object->relocations[1].symbol_file_index != consume_layout->file_index ||
        object->relocations[1].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[1].addend_known != CTOOL_TRUE || object->relocations[1].addend != -4 ||
        object->relocations[2].relocation_section_file_index != rel_text->file_index ||
        object->relocations[2].entry_index != 2u ||
        object->relocations[2].target_section_file_index != text->file_index ||
        object->relocations[2].offset != 205u ||
        object->relocations[2].symbol_file_index != consume_child->file_index ||
        object->relocations[2].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[2].addend_known != CTOOL_TRUE || object->relocations[2].addend != -4) {
        (void)fprintf(stderr, "automatic object call relocation differs\n");
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "automatic object decode failed at %u (0x%02x)\n",
                          (unsigned int)cursor, (unsigned int)text->contents.data[cursor]);
            return 0;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            return_count++;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            call_count++;
        }
        cursor += decoded.consumed;
    }
    if (cursor != text->contents.size || return_count != 5u || call_count != 3u) {
        (void)fprintf(stderr, "automatic object instruction inventory differs\n");
        return 0;
    }
    return 1;
}

int run_automatic_object(const char *host_root) {
    static const char source[] = "typedef unsigned int ctool_u32;\n"
                                 "typedef unsigned char ctool_u8;\n"
                                 "typedef struct { ctool_u32 left; ctool_u32 right; } pair_t;\n"
                                 "void consume_bytes(ctool_u8 *bytes);\n"
                                 "void consume_layout(ctool_u8 *bytes, ctool_u32 *words);\n"
                                 "void consume_child(ctool_u32 *child);\n"
                                 "ctool_u32 automatic_array(ctool_u32 index, ctool_u32 value) {\n"
                                 "  ctool_u32 section_map[4];\n"
                                 "  section_map[index] = value;\n"
                                 "  return section_map[index];\n"
                                 "}\n"
                                 "ctool_u32 automatic_record(ctool_u32 value) {\n"
                                 "  pair_t pair;\n"
                                 "  pair.right = value;\n"
                                 "  return pair.right;\n"
                                 "}\n"
                                 "void automatic_bytes(void) {\n"
                                 "  ctool_u8 bytes[3];\n"
                                 "  consume_bytes(bytes);\n"
                                 "}\n"
                                 "void automatic_mixed(void) {\n"
                                 "  ctool_u8 padding_bytes[3];\n"
                                 "  ctool_u32 words[2];\n"
                                 "  consume_layout(padding_bytes, words);\n"
                                 "}\n"
                                 "void automatic_children(ctool_u32 index) {\n"
                                 "  ctool_u32 children[3];\n"
                                 "  consume_child(&children[index]);\n"
                                 "}\n";
    static const char oversized_source[] = "typedef unsigned int ctool_u32;\n"
                                           "typedef unsigned char ctool_u8;\n"
                                           "void consume_word(ctool_u32 *value);\n"
                                           "void consume_bytes(ctool_u8 *bytes);\n"
                                           "void oversized_automatic(void) {\n"
                                           "  ctool_u32 first;\n"
                                           "  ctool_u8 bytes[4294967295u];\n"
                                           "  consume_word(&first);\n"
                                           "  consume_bytes(bytes);\n"
                                           "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t oversized_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_object = NULL;
    ctool_u32 first_object_size = 0u;
    ctool_arena_mark_t mark;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&oversized_unit, 0, sizeof(oversized_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/automatic-object.c", source, &unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 256u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "automatic object buffer")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "automatic object emission") || bytes.size == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_object_size = bytes.size;
    first_object = (ctool_u8 *)malloc((size_t)first_object_size);
    if (first_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_object, bytes.data, (size_t)first_object_size);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, output);
    bytes = ctool_buffer_view(output);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat automatic object emission") ||
        bytes.size != first_object_size ||
        memcmp(bytes.data, first_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "automatic object emission is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/automatic-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read automatic object") ||
        !validate_automatic_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/oversized-automatic-object.c", oversized_source,
                               &oversized_unit) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &oversized_unit, output, CTOOL_ERR_OVERFLOW, CTOOL_C_EMIT_DIAG_LIMIT,
            "CupidC object emission exceeded a configured resource limit",
            "oversized automatic object")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_object);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("automatic-objects: ok");
        return 0;
    }
    return 1;
}

static int validate_void_cast_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_u8 function_bytes[] = {
        0x55u, 0x89u, 0xe5u, 0x8bu, 0x85u, 0x08u, 0x00u, 0x00u, 0x00u, 0x50u,
        0x58u, 0x8bu, 0x85u, 0x0cu, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x8bu,
        0x85u, 0x10u, 0x00u, 0x00u, 0x00u, 0x50u, 0x58u, 0x83u, 0xecu, 0x08u,
        0xe8u, 0xfcu, 0xffu, 0xffu, 0xffu, 0x83u, 0xc4u, 0x08u, 0xc9u, 0xc3u};
    static const ctool_x86_mnemonic_t instructions[] = {
        CTOOL_X86_MN_PUSH, CTOOL_X86_MN_MOV,  CTOOL_X86_MN_MOV,   CTOOL_X86_MN_PUSH,
        CTOOL_X86_MN_POP,  CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH,  CTOOL_X86_MN_POP,
        CTOOL_X86_MN_MOV,  CTOOL_X86_MN_PUSH, CTOOL_X86_MN_POP,   CTOOL_X86_MN_SUB,
        CTOOL_X86_MN_CALL, CTOOL_X86_MN_ADD,  CTOOL_X86_MN_LEAVE, CTOOL_X86_MN_RET};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *sink = obj_test_find_symbol(object, "sink");
    const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, "discard_values");
    if (text == NULL || rel_text == NULL || sink == NULL || function == NULL ||
        text->contents.size != (ctool_u32)sizeof(function_bytes) || text->relocation_count != 1u ||
        object->symbol_count != 3u || object->relocation_count != 1u ||
        !obj_test_symbol_matches(sink, 1u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u, 0u) ||
        !obj_test_symbol_matches(function, 2u, CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                 CTOOL_ELF32_SYMBOL_DEFINED, text->file_index, 0u,
                                 (ctool_u32)sizeof(function_bytes)) ||
        object->relocations[0].relocation_section_file_index != rel_text->file_index ||
        object->relocations[0].entry_index != 0u ||
        object->relocations[0].target_section_file_index != text->file_index ||
        object->relocations[0].offset != 31u ||
        object->relocations[0].symbol_file_index != sink->file_index ||
        object->relocations[0].type != CTOOL_ELF32_R_386_PC32 ||
        object->relocations[0].addend_known != CTOOL_TRUE || object->relocations[0].addend != -4 ||
        !obj_test_decode_function(job, text, function, instructions,
                                  (ctool_u32)(sizeof(instructions) / sizeof(instructions[0])),
                                  function_bytes, (ctool_u32)sizeof(function_bytes),
                                  (const ctool_u32 *)0, 0u, "void-cast discard_values")) {
        (void)fprintf(stderr, "void-cast object differs\n");
        return 0;
    }
    return 1;
}

int run_void_cast_object(const char *host_root) {
    static const char wide_source[] = "void discard_wide(long long *value) { (void)*value; }\n";
    static const char float_source[] =
        "void discard_float(volatile float *value) { (void)*value; }\n";
    static const char record_source[] =
        "struct pair { unsigned int left; unsigned int right; };\n"
        "void discard_record(struct pair *value) { (void)*value; }\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t wide_unit;
    ctool_c_translation_unit_t float_unit;
    ctool_c_translation_unit_t record_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 expected_object_size = 0u;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/void-cast-object.c", void_cast_object_source, &unit) ||
        unit.function_definition_count != 1u || !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        (void)fprintf(stderr, "void-cast object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "void-cast object buffers")) {
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first void-cast object") || bytes.size == 0u ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "first void-cast object emission differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object_size = bytes.size;
    expected_object = (ctool_u8 *)malloc((size_t)expected_object_size);
    if (expected_object == NULL) {
        (void)fprintf(stderr, "void-cast object snapshot allocation failed\n");
        goto cleanup;
    }
    (void)memcpy(expected_object, bytes.data, (size_t)bytes.size);

    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat void-cast object") ||
        bytes.size != expected_object_size ||
        memcmp(bytes.data, expected_object, (size_t)bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "void-cast object emission is not deterministic\n");
        goto cleanup;
    }

    object_source.path.text = ctool_string("/void-cast-object.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read void-cast object") ||
        !validate_void_cast_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/wide-void-cast-object.c", wide_source, &wide_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &wide_unit, second,
                                                       "wide void-cast object operand") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/float-void-cast-object.c", float_source, &float_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &float_unit, second,
                                                       "floating void-cast object operand") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/record-void-cast-object.c", record_source, &record_unit) ||
        !obj_test_expect_object_success_preserves_unit(job, &record_unit, second,
                                                       "record void-cast object operand")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expected_object);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("void-casts: ok");
        return 0;
    }
    return 1;
}

ctool_u32 structure_text_fingerprint(ctool_bytes_t bytes) {
    ctool_u32 fingerprint = 2166136261u;
    ctool_u32 index;
    for (index = 0u; index < bytes.size; index++) {
        fingerprint ^= bytes.data[index];
        fingerprint *= 16777619u;
    }
    return fingerprint;
}

static int validate_structure_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                       const ctool_elf32_symbol_t *symbol,
                                       const structure_function_expectation_t *expected) {
    ctool_u32 cursor = 0u;
    ctool_u32 frame_index = 0u;
    ctool_u32 move_count = 0u;
    ctool_u32 zero_count = 0u;
    ctool_u32 cld_count = 0u;
    ctool_u32 direct_call_count = 0u;
    ctool_u32 indirect_call_count = 0u;
    ctool_u32 plain_return_count = 0u;
    ctool_u32 cleanup_return_count = 0u;
    ctool_u32 caller_cleanup_count = 0u;
    ctool_x86_mnemonic_t last_mnemonic = CTOOL_X86_MN_INVALID;
    if (!obj_test_symbol_matches(symbol, symbol->file_index, CTOOL_ELF32_BIND_GLOBAL,
                                 CTOOL_ELF32_SYMBOL_FUNCTION, CTOOL_ELF32_SYMBOL_DEFINED,
                                 text->file_index, expected->value, expected->size)) {
        (void)fprintf(stderr, "%s: symbol range differs\n", expected->name);
        return 0;
    }
    while (cursor < symbol->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + symbol->value + cursor, symbol->size - cursor);
        ctool_u32 operand_index;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: instruction at %u does not decode\n", expected->name,
                          cursor);
            return 0;
        }
        last_mnemonic = decoded.instruction.mnemonic;
        for (operand_index = 0u; operand_index < decoded.instruction.operand_count;
             operand_index++) {
            const ctool_x86_operand_t *operand = &decoded.instruction.operands[operand_index];
            if (operand->kind == CTOOL_X86_OPERAND_MEMORY &&
                operand->as.memory.base.class_id == CTOOL_X86_REG_GPR32 &&
                operand->as.memory.base.index == 5u &&
                operand->as.memory.displacement.kind == CTOOL_X86_VALUE_CONSTANT &&
                (ctool_i32)operand->as.memory.displacement.bits > 0) {
                ctool_i32 displacement = (ctool_i32)operand->as.memory.displacement.bits;
                if (frame_index >= expected->positive_frame_offset_count ||
                    displacement != expected->positive_frame_offsets[frame_index]) {
                    (void)fprintf(stderr, "%s: positive EBP displacement %u differs\n",
                                  expected->name, frame_index);
                    return 0;
                }
                frame_index++;
            }
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CLD) {
            cld_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_MOVSB) {
            if (decoded.instruction.prefixes != CTOOL_X86_PREFIX_REP) {
                (void)fprintf(stderr, "%s: MOVSB is not repeated\n", expected->name);
                return 0;
            }
            move_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_STOSB) {
            if (decoded.instruction.prefixes != CTOOL_X86_PREFIX_REP) {
                (void)fprintf(stderr, "%s: STOSB is not repeated\n", expected->name);
                return 0;
            }
            zero_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            if (decoded.instruction.operand_count != 1u) {
                (void)fprintf(stderr, "%s: call shape differs\n", expected->name);
                return 0;
            }
            if (decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) {
                direct_call_count++;
            } else if (decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                       decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                       decoded.instruction.operands[0].as.reg.index == 0u) {
                indirect_call_count++;
            } else {
                (void)fprintf(stderr, "%s: call target differs\n", expected->name);
                return 0;
            }
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_ADD &&
                   decoded.instruction.operand_count == 2u &&
                   decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   decoded.instruction.operands[0].as.reg.class_id == CTOOL_X86_REG_GPR32 &&
                   decoded.instruction.operands[0].as.reg.index == 4u &&
                   decoded.instruction.operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE) {
            if (expected->caller_cleanup == 0u ||
                decoded.instruction.operands[1].as.value.kind != CTOOL_X86_VALUE_CONSTANT ||
                decoded.instruction.operands[1].as.value.bits != expected->caller_cleanup) {
                (void)fprintf(stderr, "%s: caller cleanup differs\n", expected->name);
                return 0;
            }
            caller_cleanup_count++;
        } else if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            if (decoded.instruction.operand_count == 0u && decoded.encoding.field_count == 0u) {
                plain_return_count++;
            } else if (decoded.instruction.operand_count == 1u &&
                       decoded.instruction.operands[0].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                       decoded.instruction.operands[0].width_bits == 16u &&
                       decoded.instruction.operands[0].encoding_bits == 16u &&
                       decoded.instruction.operands[0].as.value.kind == CTOOL_X86_VALUE_CONSTANT &&
                       decoded.instruction.operands[0].as.value.bits == 4u &&
                       decoded.encoding.field_count == 1u &&
                       decoded.encoding.fields[0].kind == CTOOL_X86_FIELD_IMMEDIATE &&
                       decoded.encoding.fields[0].byte_width == 2u) {
                cleanup_return_count++;
            } else {
                (void)fprintf(stderr, "%s: return cleanup differs\n", expected->name);
                return 0;
            }
        }
        cursor += decoded.consumed;
    }
    if (cursor != symbol->size || frame_index != expected->positive_frame_offset_count ||
        move_count != expected->move_count || zero_count != expected->zero_count ||
        cld_count != move_count + zero_count || direct_call_count != expected->direct_call_count ||
        indirect_call_count != expected->indirect_call_count ||
        plain_return_count != expected->plain_return_count ||
        cleanup_return_count != expected->cleanup_return_count ||
        caller_cleanup_count != (expected->caller_cleanup == 0u ? 0u : 1u) ||
        last_mnemonic != CTOOL_X86_MN_RET) {
        (void)fprintf(stderr, "%s: decoded ABI inventory differs\n", expected->name);
        return 0;
    }
    return 1;
}

static int validate_structure_value_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const ctool_i32 call8_frame[] = {8};
    static const ctool_i32 call12_frame[] = {8};
    static const ctool_i32 call3_frame[] = {8};
    static const ctool_i32 copy8_frame[] = {12, 8};
    static const ctool_i32 copy12_frame[] = {12, 8};
    static const ctool_i32 bridge_frame[] = {12, 16, 28, 8};
    static const ctool_i32 indirect_frame[] = {12, 16, 20, 32, 8};
    static const ctool_i32 assign_frame[] = {16, 12, 8};
    static const structure_function_expectation_t functions[] = {
        {"call8", 0u, 114u, call8_frame, 1u, 2u, 1u, 1u, 0u, 1u, 0u, 32u},
        {"call12", 114u, 114u, call12_frame, 1u, 2u, 1u, 1u, 0u, 1u, 0u, 44u},
        {"call3", 228u, 114u, call3_frame, 1u, 2u, 1u, 1u, 0u, 1u, 0u, 36u},
        {"copy8", 342u, 61u, copy8_frame, 2u, 2u, 0u, 0u, 0u, 0u, 1u, 0u},
        {"copy12", 403u, 61u, copy12_frame, 2u, 2u, 0u, 0u, 0u, 0u, 1u, 0u},
        {"bridge", 464u, 149u, bridge_frame, 4u, 3u, 1u, 1u, 0u, 0u, 1u, 32u},
        {"indirect_bridge", 613u, 157u, indirect_frame, 5u, 3u, 1u, 0u, 1u, 0u, 1u, 48u},
        {"assign8", 770u, 134u, assign_frame, 3u, 5u, 0u, 0u, 0u, 0u, 1u, 0u}};
    static const ctool_u32 relocation_offsets[] = {103u, 217u, 331u, 578u};
    static const ctool_u32 relocation_symbol_indices[] = {1u, 2u, 4u, 3u};
    static const char *const relocation_symbols[] = {"take8", "take12", "take3", "transform"};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    ctool_u32 index;
    if (text == (const ctool_elf32_section_t *)0 || rel_text == (const ctool_elf32_section_t *)0 ||
        text->contents.size != 904u || structure_text_fingerprint(text->contents) != 0x1d1033a6u ||
        text->relocation_count != 4u || text->relocation_first != 0u ||
        object->relocation_count != 4u || object->relocations == NULL ||
        object->symbol_count != 13u || object->symbols == NULL ||
        object->symbols[0].file_index != 0u || object->symbols[0].name.size != 0u ||
        object->symbols[0].binding != CTOOL_ELF32_BIND_LOCAL ||
        object->symbols[0].type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        object->symbols[0].placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        object->symbols[0].section_file_index != CTOOL_ELF32_NO_SECTION ||
        object->symbols[0].value != 0u || object->symbols[0].size != 0u) {
        (void)fprintf(stderr,
                      "structure object inventory differs: text=%u "
                      "fingerprint=%08x text-relocations=%u relocations=%u "
                      "symbols=%u\n",
                      text == (const ctool_elf32_section_t *)0 ? 0u : text->contents.size,
                      text == (const ctool_elf32_section_t *)0
                          ? 0u
                          : structure_text_fingerprint(text->contents),
                      text == (const ctool_elf32_section_t *)0 ? 0u : text->relocation_count,
                      object->relocation_count, object->symbol_count);
        return 0;
    }
    for (index = 0u; index < 4u; index++) {
        const ctool_elf32_symbol_t *external =
            obj_test_find_symbol(object, relocation_symbols[index]);
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (!obj_test_symbol_matches(external, relocation_symbol_indices[index],
                                     CTOOL_ELF32_BIND_GLOBAL, CTOOL_ELF32_SYMBOL_FUNCTION,
                                     CTOOL_ELF32_SYMBOL_UNDEFINED, CTOOL_ELF32_NO_SECTION, 0u,
                                     0u) ||
            relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->offset != relocation_offsets[index] ||
            relocation->symbol_file_index != external->file_index ||
            relocation->type != CTOOL_ELF32_R_386_PC32 || relocation->addend_known != CTOOL_TRUE ||
            relocation->addend != -4) {
            (void)fprintf(stderr, "structure relocation %u differs\n", index);
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(functions) / sizeof(functions[0])); index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, functions[index].name);
        if (function == (const ctool_elf32_symbol_t *)0 || function->file_index != index + 5u ||
            !validate_structure_function(job, text, function, &functions[index])) {
            return 0;
        }
    }
    return 1;
}

int run_structure_value_object(const char *host_root) {
    static const char source[] = "typedef unsigned int u32;\n"
                                 "typedef struct { unsigned char bytes[3]; } s3_t;\n"
                                 "typedef struct { u32 a; u32 b; } s8_t;\n"
                                 "typedef struct { u32 a; u32 b; u32 c; } s12_t;\n"
                                 "extern u32 take8(u32 before, s8_t value, u32 after);\n"
                                 "extern u32 take12(u32 before, s12_t value, u32 after);\n"
                                 "extern s8_t transform(u32 before, s12_t value, u32 after);\n"
                                 "extern u32 take3(u32 before, s3_t value, u32 after);\n"
                                 "u32 call8(s8_t value) {\n"
                                 "  return take8(0x11111111u, value, 0x22222222u);\n"
                                 "}\n"
                                 "u32 call12(s12_t value) {\n"
                                 "  return take12(0x11111111u, value, 0x22222222u);\n"
                                 "}\n"
                                 "u32 call3(s3_t value) {\n"
                                 "  return take3(0x11111111u, value, 0x22222222u);\n"
                                 "}\n"
                                 "s8_t copy8(s8_t value) { return value; }\n"
                                 "s12_t copy12(s12_t value) { return value; }\n"
                                 "s8_t bridge(u32 before, s12_t value, u32 after) {\n"
                                 "  return transform(before, value, after);\n"
                                 "}\n"
                                 "s8_t indirect_bridge(s8_t (*function)(u32, s12_t, u32),\n"
                                 "                     u32 before, s12_t value, u32 after) {\n"
                                 "  return function(before, value, after);\n"
                                 "}\n"
                                 "s8_t assign8(s8_t *target, s8_t value) {\n"
                                 "  s8_t local = value;\n"
                                 "  return *target = local;\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u8 *expected_object = NULL;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/structure-value-object.c", source, &unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "structure value object buffers")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "first structure value object") ||
        first_bytes.size == 0u || ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    expected_object = (ctool_u8 *)malloc((size_t)first_bytes.size);
    if (expected_object == NULL) {
        goto cleanup;
    }
    (void)memcpy(expected_object, first_bytes.data, (size_t)first_bytes.size);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    second_bytes = ctool_buffer_view(second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat structure value object") ||
        second_bytes.size != first_bytes.size ||
        memcmp(second_bytes.data, expected_object, (size_t)second_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    object_source.path.text = ctool_string("/structure-value-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read structure value object") ||
        !validate_structure_value_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(expected_object);
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("structure-values: ok");
        return 0;
    }
    return 1;
}

static int call_alignment_adjust_stack(const ctool_x86_instruction_t *instruction,
                                       ctool_u32 *esp_residue, ctool_u32 *ebp_residue,
                                       int *ebp_known) {
    const ctool_x86_operand_t *left;
    const ctool_x86_operand_t *right;
    if (instruction == NULL || esp_residue == NULL || ebp_residue == NULL || ebp_known == NULL) {
        return 0;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_PUSH) {
        *esp_residue = (*esp_residue + 12u) & 15u;
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_POP) {
        if (instruction->operand_count == 1u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            aggregate_register_is(instruction->operands[0].as.reg, 4u) != 0) {
            return 0;
        }
        *esp_residue = (*esp_residue + 4u) & 15u;
        if (instruction->operand_count == 1u &&
            instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
            aggregate_register_is(instruction->operands[0].as.reg, 5u) != 0) {
            *ebp_known = 0;
        }
        return 1;
    }
    if (instruction->mnemonic == CTOOL_X86_MN_LEAVE) {
        if (*ebp_known == 0) {
            return 0;
        }
        *esp_residue = (*ebp_residue + 4u) & 15u;
        *ebp_known = 0;
        return 1;
    }
    if (instruction->operand_count == 2u) {
        left = &instruction->operands[0];
        right = &instruction->operands[1];
        if (instruction->mnemonic == CTOOL_X86_MN_MOV && left->kind == CTOOL_X86_OPERAND_REGISTER &&
            right->kind == CTOOL_X86_OPERAND_REGISTER &&
            aggregate_register_is(left->as.reg, 5u) != 0 &&
            aggregate_register_is(right->as.reg, 4u) != 0) {
            *ebp_residue = *esp_residue;
            *ebp_known = 1;
            return 1;
        }
        if ((instruction->mnemonic == CTOOL_X86_MN_ADD ||
             instruction->mnemonic == CTOOL_X86_MN_SUB) &&
            left->kind == CTOOL_X86_OPERAND_REGISTER &&
            aggregate_register_is(left->as.reg, 4u) != 0 &&
            right->kind == CTOOL_X86_OPERAND_IMMEDIATE &&
            right->as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
            ctool_u32 amount = right->as.value.bits & 15u;
            *esp_residue = instruction->mnemonic == CTOOL_X86_MN_ADD
                               ? (*esp_residue + amount) & 15u
                               : (*esp_residue + 16u - amount) & 15u;
            return 1;
        }
        if (left->kind == CTOOL_X86_OPERAND_REGISTER &&
            (aggregate_register_is(left->as.reg, 4u) != 0 ||
             aggregate_register_is(left->as.reg, 5u) != 0) &&
            instruction->mnemonic != CTOOL_X86_MN_CMP &&
            instruction->mnemonic != CTOOL_X86_MN_TEST) {
            return 0;
        }
        if (instruction->mnemonic == CTOOL_X86_MN_XCHG &&
            right->kind == CTOOL_X86_OPERAND_REGISTER &&
            (aggregate_register_is(right->as.reg, 4u) != 0 ||
             aggregate_register_is(right->as.reg, 5u) != 0)) {
            return 0;
        }
    } else if (instruction->operand_count == 1u &&
               instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
               (aggregate_register_is(instruction->operands[0].as.reg, 4u) != 0 ||
                aggregate_register_is(instruction->operands[0].as.reg, 5u) != 0) &&
               instruction->mnemonic != CTOOL_X86_MN_CALL &&
               instruction->mnemonic != CTOOL_X86_MN_JMP) {
        return 0;
    }
    switch (instruction->mnemonic) {
        case CTOOL_X86_MN_PUSHA:
        case CTOOL_X86_MN_PUSHAD:
        case CTOOL_X86_MN_PUSHF:
        case CTOOL_X86_MN_PUSHFD:
        case CTOOL_X86_MN_POPA:
        case CTOOL_X86_MN_POPAD:
        case CTOOL_X86_MN_POPF:
        case CTOOL_X86_MN_POPFD:
            return 0;
        default:
            break;
    }
    return 1;
}

typedef struct {
    ctool_u32 esp_residue;
    ctool_u32 ebp_residue;
    int ebp_known;
    int reached;
} call_alignment_state_t;

static int call_alignment_is_conditional_jump(ctool_x86_mnemonic_t mnemonic) {
    switch (mnemonic) {
        case CTOOL_X86_MN_JA:
        case CTOOL_X86_MN_JAE:
        case CTOOL_X86_MN_JB:
        case CTOOL_X86_MN_JBE:
        case CTOOL_X86_MN_JE:
        case CTOOL_X86_MN_JG:
        case CTOOL_X86_MN_JGE:
        case CTOOL_X86_MN_JL:
        case CTOOL_X86_MN_JLE:
        case CTOOL_X86_MN_JNE:
        case CTOOL_X86_MN_JNO:
        case CTOOL_X86_MN_JNP:
        case CTOOL_X86_MN_JNS:
        case CTOOL_X86_MN_JO:
        case CTOOL_X86_MN_JP:
        case CTOOL_X86_MN_JS:
            return 1;
        default:
            return 0;
    }
}

int call_alignment_branch_target(const ctool_x86_decoded_t *decoded, ctool_u32 cursor,
                                 ctool_u32 function_size, ctool_u32 *target_out) {
    int64_t target;
    int32_t displacement;
    if (decoded == NULL || target_out == NULL || decoded->instruction.operand_count != 1u ||
        decoded->instruction.operands[0].kind != CTOOL_X86_OPERAND_RELATIVE ||
        decoded->instruction.operands[0].as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
        return 0;
    }
    displacement = (int32_t)decoded->instruction.operands[0].as.value.bits;
    target = (int64_t)cursor + (int64_t)decoded->consumed + (int64_t)displacement;
    if (target < 0 || target >= (int64_t)function_size) {
        return 0;
    }
    *target_out = (ctool_u32)target;
    return 1;
}

static int call_alignment_record_state(ctool_u32 function_size, ctool_u32 target,
                                       const ctool_u8 *instruction_starts,
                                       const call_alignment_state_t *incoming,
                                       call_alignment_state_t *states, ctool_u32 *worklist,
                                       ctool_u32 *worklist_count, ctool_u32 *join_count,
                                       const char *context) {
    call_alignment_state_t *state;
    if (instruction_starts == NULL || incoming == NULL || states == NULL || worklist == NULL ||
        worklist_count == NULL || join_count == NULL || context == NULL ||
        target >= function_size || instruction_starts[target] == 0u) {
        (void)fprintf(stderr, "%s: control-flow target %u differs\n", context,
                      (unsigned int)target);
        return 0;
    }
    state = &states[target];
    if (state->reached == 0) {
        if (*worklist_count >= function_size) {
            (void)fprintf(stderr, "%s: control-flow worklist overflowed\n", context);
            return 0;
        }
        *state = *incoming;
        state->reached = 1;
        worklist[(*worklist_count)++] = target;
        return 1;
    }
    if (state->esp_residue != incoming->esp_residue || state->ebp_known != incoming->ebp_known ||
        (state->ebp_known != 0 && state->ebp_residue != incoming->ebp_residue)) {
        (void)fprintf(stderr, "%s: stack state differs at control-flow join %u\n", context,
                      (unsigned int)target);
        return 0;
    }
    (*join_count)++;
    return 1;
}

int validate_call_alignment_function(ctool_job_t *job, const ctool_elf32_section_t *text,
                                     const ctool_elf32_symbol_t *function, ctool_u32 expected_calls,
                                     ctool_u32 callee_cleanup_call_mask,
                                     ctool_u32 minimum_conditional_jumps, ctool_u32 minimum_joins,
                                     ctool_u32 minimum_back_edges, const char *context) {
    ctool_u8 *instruction_starts = NULL;
    call_alignment_state_t *states = NULL;
    ctool_u32 *worklist = NULL;
    ctool_u32 decode_cursor = 0u;
    ctool_u32 worklist_count = 0u;
    ctool_u32 worklist_cursor = 0u;
    ctool_u32 call_count = 0u;
    ctool_u32 conditional_jump_count = 0u;
    ctool_u32 join_count = 0u;
    ctool_u32 back_edge_count = 0u;
    int passed = 0;
    if (job == NULL || text == NULL || function == NULL || context == NULL ||
        function->size == 0u || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        goto cleanup;
    }
    instruction_starts = (ctool_u8 *)calloc((size_t)function->size, sizeof(*instruction_starts));
    states = (call_alignment_state_t *)calloc((size_t)function->size, sizeof(*states));
    worklist = (ctool_u32 *)calloc((size_t)function->size, sizeof(*worklist));
    if (instruction_starts == NULL || states == NULL || worklist == NULL) {
        (void)fprintf(stderr, "%s: control-flow allocation failed\n", context);
        goto cleanup;
    }
    while (decode_cursor < function->size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining = ctool_bytes(text->contents.data + function->value + decode_cursor,
                                              function->size - decode_cursor);
        ctool_status_t status;
        instruction_starts[decode_cursor] = 1u;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: decode failed at %u\n", context,
                          (unsigned int)decode_cursor);
            goto cleanup;
        }
        decode_cursor += decoded.consumed;
    }
    if (decode_cursor != function->size) {
        (void)fprintf(stderr, "%s: decoded function size differs\n", context);
        goto cleanup;
    }
    states[0].esp_residue = 12u;
    states[0].ebp_residue = 0u;
    states[0].ebp_known = 0;
    states[0].reached = 1;
    worklist[worklist_count++] = 0u;
    while (worklist_cursor < worklist_count) {
        ctool_u32 cursor = worklist[worklist_cursor++];
        call_alignment_state_t outgoing = states[cursor];
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_u32 fallthrough;
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: reachable decode failed at %u\n", context,
                          (unsigned int)cursor);
            goto cleanup;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_CALL) {
            if (outgoing.esp_residue != 0u) {
                (void)fprintf(stderr, "%s: call %u has ESP residue %u instead of zero\n", context,
                              (unsigned int)call_count, (unsigned int)outgoing.esp_residue);
                goto cleanup;
            }
            if (call_count < 32u && (callee_cleanup_call_mask & (1u << call_count)) != 0u) {
                outgoing.esp_residue = (outgoing.esp_residue + 4u) & 15u;
            }
            call_count++;
        }
        if (!call_alignment_adjust_stack(&decoded.instruction, &outgoing.esp_residue,
                                         &outgoing.ebp_residue, &outgoing.ebp_known)) {
            (void)fprintf(stderr, "%s: stack model failed at %u\n", context, (unsigned int)cursor);
            goto cleanup;
        }
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_RET) {
            continue;
        }
        fallthrough = cursor + decoded.consumed;
        if (decoded.instruction.mnemonic == CTOOL_X86_MN_JMP ||
            call_alignment_is_conditional_jump(decoded.instruction.mnemonic) != 0) {
            ctool_u32 target;
            if (call_alignment_is_conditional_jump(decoded.instruction.mnemonic) != 0) {
                conditional_jump_count++;
            }
            if (!call_alignment_branch_target(&decoded, cursor, function->size, &target) ||
                !call_alignment_record_state(function->size, target, instruction_starts, &outgoing,
                                             states, worklist, &worklist_count, &join_count,
                                             context)) {
                goto cleanup;
            }
            if (target <= cursor) {
                back_edge_count++;
            }
            if (decoded.instruction.mnemonic == CTOOL_X86_MN_JMP) {
                continue;
            }
        }
        if (fallthrough >= function->size ||
            !call_alignment_record_state(function->size, fallthrough, instruction_starts, &outgoing,
                                         states, worklist, &worklist_count, &join_count, context)) {
            goto cleanup;
        }
    }
    if (call_count != expected_calls || conditional_jump_count < minimum_conditional_jumps ||
        join_count < minimum_joins || back_edge_count < minimum_back_edges) {
        (void)fprintf(stderr,
                      "%s: CFG inventory differs: calls=%u conditional=%u "
                      "joins=%u back_edges=%u\n",
                      context, (unsigned int)call_count, (unsigned int)conditional_jump_count,
                      (unsigned int)join_count, (unsigned int)back_edge_count);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(worklist);
    free(states);
    free(instruction_starts);
    return passed;
}

#define CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT 128u
#define CALL_ALIGNMENT_SYMBOLIC_ENTRY_SLOT (CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT / 2u)
#define CALL_ALIGNMENT_SYMBOLIC_SAVED_FRAME_SLOTS 1u
#define CALL_ALIGNMENT_SYMBOLIC_CALLEE_BITS 0xc011ee00u

static int call_alignment_symbolic_stack_slot(const ctool_x86_memory_t *memory, ctool_u32 esp_slot,
                                              ctool_u32 *slot_out) {
    int64_t slot;
    ctool_i32 displacement;
    if (memory == NULL || slot_out == NULL || memory->address_bits != 32u ||
        aggregate_register_is(memory->base, 4u) == 0 ||
        memory->index.class_id != CTOOL_X86_REG_NONE ||
        memory->displacement.kind != CTOOL_X86_VALUE_CONSTANT) {
        return 0;
    }
    displacement = (ctool_i32)memory->displacement.bits;
    if ((displacement % 4) != 0) {
        return 0;
    }
    slot = (int64_t)esp_slot + (int64_t)(displacement / 4);
    if (slot < 0 || slot >= (int64_t)CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT) {
        return 0;
    }
    *slot_out = (ctool_u32)slot;
    return 1;
}

static aggregate_symbolic_value_t call_alignment_read_symbolic_operand(
    const ctool_x86_operand_t *operand, const aggregate_symbolic_value_t registers[8],
    const aggregate_symbolic_value_t stack[CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT],
    ctool_u32 esp_slot) {
    aggregate_symbolic_value_t value;
    ctool_i32 frame_offset;
    ctool_u32 slot;
    if (operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
        call_alignment_symbolic_stack_slot(&operand->as.memory, esp_slot, &slot)) {
        return stack[slot];
    }
    if (operand != NULL && operand->kind == CTOOL_X86_OPERAND_MEMORY &&
        aggregate_memory_frame_offset(&operand->as.memory, registers, &frame_offset) != 0 &&
        frame_offset == 8) {
        value = aggregate_unknown_value();
        value.kind = AGGREGATE_SYMBOLIC_CONSTANT;
        value.bits = CALL_ALIGNMENT_SYMBOLIC_CALLEE_BITS;
        return value;
    }
    return aggregate_read_operand(operand, registers);
}

int validate_call_alignment_arguments(ctool_job_t *job, const ctool_elf32_section_t *text,
                                      const ctool_elf32_symbol_t *function, ctool_bool indirect,
                                      const char *context) {
    static const ctool_u32 expected_arguments[] = {0x11223344u, 0x55667788u, 0x99aabbccu};
    aggregate_symbolic_value_t registers[8];
    aggregate_symbolic_value_t stack[CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT];
    ctool_u32 argument_count =
        (ctool_u32)(sizeof(expected_arguments) / sizeof(expected_arguments[0]));
    ctool_u32 call_slot = CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT;
    ctool_u32 esp_slot = CALL_ALIGNMENT_SYMBOLIC_ENTRY_SLOT;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    if (job == NULL || text == NULL || function == NULL || context == NULL ||
        (indirect != CTOOL_FALSE && indirect != CTOOL_TRUE) || text->contents.data == NULL ||
        function->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        function->section_file_index != text->file_index || function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    for (index = 0u; index < 8u; index++) {
        registers[index] = aggregate_unknown_value();
    }
    for (index = 0u; index < CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT; index++) {
        stack[index] = aggregate_unknown_value();
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: argument decode failed at %u\n", context,
                          (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_PUSH && instruction->operand_count == 1u) {
            if (esp_slot == 0u) {
                (void)fprintf(stderr, "%s: symbolic stack overflowed\n", context);
                return 0;
            }
            esp_slot--;
            stack[esp_slot] = call_alignment_read_symbolic_operand(&instruction->operands[0],
                                                                   registers, stack, esp_slot + 1u);
        } else if (instruction->mnemonic == CTOOL_X86_MN_POP && instruction->operand_count == 1u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER) {
            ctool_u32 destination;
            if (esp_slot >= CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT ||
                aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0) {
                (void)fprintf(stderr, "%s: symbolic stack underflowed\n", context);
                return 0;
            }
            registers[destination] = stack[esp_slot++];
        } else if (instruction->mnemonic == CTOOL_X86_MN_LEA && instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_MEMORY) {
            ctool_i32 frame_offset;
            ctool_u32 destination;
            if (aggregate_gpr_index(instruction->operands[0].as.reg, &destination) == 0 ||
                aggregate_memory_frame_offset(&instruction->operands[1].as.memory, registers,
                                              &frame_offset) == 0) {
                return 0;
            }
            registers[destination] = aggregate_unknown_value();
            registers[destination].kind = AGGREGATE_SYMBOLIC_FRAME_ADDRESS;
            registers[destination].frame_offset = frame_offset;
        } else if (instruction->mnemonic == CTOOL_X86_MN_MOV && instruction->operand_count == 2u) {
            const ctool_x86_operand_t *destination = &instruction->operands[0];
            aggregate_symbolic_value_t source = call_alignment_read_symbolic_operand(
                &instruction->operands[1], registers, stack, esp_slot);
            if (destination->kind == CTOOL_X86_OPERAND_REGISTER) {
                ctool_u32 destination_index;
                if (aggregate_gpr_index(destination->as.reg, &destination_index) == 0) {
                    return 0;
                }
                registers[destination_index] = source;
            } else if (destination->kind == CTOOL_X86_OPERAND_MEMORY) {
                ctool_u32 destination_slot;
                if (!call_alignment_symbolic_stack_slot(&destination->as.memory, esp_slot,
                                                        &destination_slot)) {
                    return 0;
                }
                stack[destination_slot] = source;
            } else {
                return 0;
            }
        } else if ((instruction->mnemonic == CTOOL_X86_MN_ADD ||
                    instruction->mnemonic == CTOOL_X86_MN_SUB) &&
                   instruction->operand_count == 2u &&
                   instruction->operands[0].kind == CTOOL_X86_OPERAND_REGISTER &&
                   aggregate_register_is(instruction->operands[0].as.reg, 4u) != 0 &&
                   instruction->operands[1].kind == CTOOL_X86_OPERAND_IMMEDIATE &&
                   instruction->operands[1].as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
            ctool_u32 byte_count = instruction->operands[1].as.value.bits;
            ctool_u32 slots;
            if ((byte_count & 3u) != 0u) {
                return 0;
            }
            slots = byte_count / 4u;
            if (instruction->mnemonic == CTOOL_X86_MN_SUB) {
                ctool_u32 previous = esp_slot;
                if (slots > esp_slot) {
                    return 0;
                }
                esp_slot -= slots;
                for (index = esp_slot; index < previous; index++) {
                    stack[index] = aggregate_unknown_value();
                }
            } else {
                ctool_u32 expected_base =
                    CALL_ALIGNMENT_SYMBOLIC_ENTRY_SLOT - CALL_ALIGNMENT_SYMBOLIC_SAVED_FRAME_SLOTS;
                if (slots > CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT - esp_slot) {
                    return 0;
                }
                if (call_slot != CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT &&
                    (esp_slot != call_slot || call_slot > expected_base ||
                     slots != expected_base - call_slot)) {
                    (void)fprintf(stderr,
                                  "%s: caller cleanup did not consume the callee, "
                                  "three arguments, and padding\n",
                                  context);
                    return 0;
                }
                esp_slot += slots;
                if (call_slot != CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT) {
                    return esp_slot == expected_base ? 1 : 0;
                }
            }
        } else if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            if (call_slot != CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT ||
                esp_slot + argument_count > CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT) {
                (void)fprintf(stderr, "%s: call stack shape differs\n", context);
                return 0;
            }
            for (index = 0u; index < argument_count; index++) {
                if (esp_slot + index >= CALL_ALIGNMENT_SYMBOLIC_SLOT_COUNT ||
                    stack[esp_slot + index].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                    stack[esp_slot + index].bits != expected_arguments[index]) {
                    (void)fprintf(stderr, "%s: argument %u was not preserved across padding\n",
                                  context, (unsigned int)index);
                    return 0;
                }
            }
            if (indirect == CTOOL_TRUE) {
                if (instruction->operand_count != 1u ||
                    instruction->operands[0].kind != CTOOL_X86_OPERAND_REGISTER ||
                    aggregate_register_is(instruction->operands[0].as.reg, 0u) == 0 ||
                    registers[0].kind != AGGREGATE_SYMBOLIC_CONSTANT ||
                    registers[0].bits != CALL_ALIGNMENT_SYMBOLIC_CALLEE_BITS) {
                    (void)fprintf(stderr,
                                  "%s: indirect callee was not preserved below the "
                                  "actual arguments\n",
                                  context);
                    return 0;
                }
            } else if (instruction->operand_count != 1u ||
                       instruction->operands[0].kind != CTOOL_X86_OPERAND_RELATIVE) {
                (void)fprintf(stderr, "%s: direct call target differs\n", context);
                return 0;
            }
            call_slot = esp_slot;
            registers[0] = aggregate_unknown_value();
        } else {
            (void)fprintf(stderr, "%s: unsupported symbolic instruction at %u\n", context,
                          (unsigned int)cursor);
            return 0;
        }
        cursor += decoded.consumed;
    }
    (void)fprintf(stderr, "%s: expected call and caller cleanup were not found\n", context);
    return 0;
}

static int validate_call_alignment_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_u32 calls;
        ctool_u32 callee_cleanup_call_mask;
        ctool_u32 conditional_jumps;
        ctool_u32 joins;
        ctool_u32 back_edges;
    } call_alignment_case_t;

    static const ctool_i32 variadic_structure_frame[] = {8};
    structure_function_expectation_t variadic_structure_expected;
    static const call_alignment_case_t cases[] = {
        {"aligned_zero", 1u, 0u, 0u, 0u, 0u},
        {"aligned_one", 1u, 0u, 0u, 0u, 0u},
        {"aligned_nested", 2u, 0u, 0u, 0u, 0u},
        {"aligned_indirect", 1u, 0u, 0u, 0u, 0u},
        {"aligned_arguments", 1u, 0u, 0u, 0u, 0u},
        {"aligned_variadic_arguments", 1u, 0u, 0u, 0u, 0u},
        {"aligned_variadic_indirect", 1u, 0u, 0u, 0u, 0u},
        {"aligned_variadic_structure", 1u, 0u, 0u, 0u, 0u},
        {"variadic_definition", 0u, 0u, 0u, 0u, 0u},
        {"aligned_branch", 3u, 0u, 1u, 1u, 0u},
        {"aligned_loop", 1u, 0u, 1u, 1u, 1u},
        {"aligned_structure", 2u, 1u, 0u, 0u, 0u},
        {"aligned_structure_indirect", 1u, 1u, 0u, 0u, 0u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *variadic_structure;
    ctool_u32 index;
    if (text == NULL || text->contents.data == NULL) {
        (void)fprintf(stderr, "call alignment text section differs\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, cases[index].name);
        if (!validate_call_alignment_function(job, text, function, cases[index].calls,
                                              cases[index].callee_cleanup_call_mask,
                                              cases[index].conditional_jumps, cases[index].joins,
                                              cases[index].back_edges, cases[index].name)) {
            return 0;
        }
    }
    if (!validate_call_alignment_arguments(job, text,
                                           obj_test_find_symbol(object, "aligned_arguments"),
                                           CTOOL_FALSE, "aligned_arguments")) {
        return 0;
    }
    if (!validate_call_alignment_arguments(
            job, text, obj_test_find_symbol(object, "aligned_variadic_arguments"), CTOOL_FALSE,
            "aligned_variadic_arguments")) {
        return 0;
    }
    if (!validate_call_alignment_arguments(
            job, text, obj_test_find_symbol(object, "aligned_variadic_indirect"), CTOOL_TRUE,
            "aligned_variadic_indirect")) {
        return 0;
    }
    variadic_structure = obj_test_find_symbol(object, "aligned_variadic_structure");
    if (variadic_structure == (const ctool_elf32_symbol_t *)0) {
        return 0;
    }
    (void)memset(&variadic_structure_expected, 0, sizeof(variadic_structure_expected));
    variadic_structure_expected.name = "aligned_variadic_structure";
    variadic_structure_expected.value = variadic_structure->value;
    variadic_structure_expected.size = variadic_structure->size;
    variadic_structure_expected.positive_frame_offsets = variadic_structure_frame;
    variadic_structure_expected.positive_frame_offset_count = 1u;
    variadic_structure_expected.move_count = 2u;
    variadic_structure_expected.zero_count = 1u;
    variadic_structure_expected.direct_call_count = 1u;
    variadic_structure_expected.plain_return_count = 1u;
    variadic_structure_expected.caller_cleanup = 32u;
    return validate_structure_function(job, text, variadic_structure, &variadic_structure_expected);
}

int run_call_alignment_object(const char *host_root) {
    static const char source[] = "typedef unsigned int u32;\n"
                                 "typedef struct { u32 first; u32 second; } pair_t;\n"
                                 "extern u32 no_args(void);\n"
                                 "extern u32 scalar1(u32 value);\n"
                                 "extern u32 scalar3(u32 first, u32 second, u32 third);\n"
                                 "extern u32 variadic3(u32 first, ...);\n"
                                 "typedef u32 (*variadic_callback_t)(u32 first, ...);\n"
                                 "extern u32 variadic_pair(u32 first, pair_t value, ...);\n"
                                 "extern pair_t pair_call(u32 before, pair_t value, u32 after);\n"
                                 "u32 aligned_zero(void) { return no_args(); }\n"
                                 "u32 aligned_one(u32 value) { return scalar1(value); }\n"
                                 "u32 aligned_nested(u32 value) {\n"
                                 "  u32 local = value;\n"
                                 "  return scalar3(local, no_args(), local);\n"
                                 "}\n"
                                 "u32 aligned_indirect(u32 (*function)(u32, u32), u32 value) {\n"
                                 "  return function(value, value);\n"
                                 "}\n"
                                 "u32 aligned_arguments(void) {\n"
                                 "  return scalar3(0x11223344u, 0x55667788u, 0x99aabbccu);\n"
                                 "}\n"
                                 "u32 aligned_variadic_arguments(void) {\n"
                                 "  return variadic3(0x11223344u, 0x55667788u, 0x99aabbccu);\n"
                                 "}\n"
                                 "u32 aligned_variadic_indirect(variadic_callback_t function) {\n"
                                 "  return function(0x11223344u, 0x55667788u, 0x99aabbccu);\n"
                                 "}\n"
                                 "u32 aligned_variadic_structure(pair_t value) {\n"
                                 "  return variadic_pair(1u, value, 2u);\n"
                                 "}\n"
                                 "u32 variadic_definition(u32 first, ...) { return first; }\n"
                                 "u32 aligned_branch(u32 value) {\n"
                                 "  u32 selected;\n"
                                 "  if (value) selected = scalar1(value);\n"
                                 "  else selected = no_args();\n"
                                 "  return scalar1(selected);\n"
                                 "}\n"
                                 "u32 aligned_loop(u32 count) {\n"
                                 "  u32 result = 0u;\n"
                                 "  while (count) {\n"
                                 "    result = scalar1(result);\n"
                                 "    count = count - 1u;\n"
                                 "  }\n"
                                 "  return result;\n"
                                 "}\n"
                                 "pair_t aligned_structure(pair_t value) {\n"
                                 "  pair_t result = pair_call(1u, value, 2u);\n"
                                 "  result.first = scalar1(result.first);\n"
                                 "  return result;\n"
                                 "}\n"
                                 "pair_t aligned_structure_indirect(\n"
                                 "    pair_t (*function)(u32, pair_t, u32), pair_t value) {\n"
                                 "  return function(1u, value, 2u);\n"
                                 "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_arena_mark_t mark;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 diagnostic_count;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/call-alignment.c", source, &unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "call alignment buffers")) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    if (!obj_test_check_status(status, CTOOL_OK, "first call alignment object") ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, second);
    if (!obj_test_check_status(status, CTOOL_OK, "repeat call alignment object") ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size == 0u || second_bytes.size != first_bytes.size ||
        memcmp(second_bytes.data, first_bytes.data, (size_t)first_bytes.size) != 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        (void)fprintf(stderr, "call alignment object is not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/call-alignment.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read call alignment object") ||
        !validate_call_alignment_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, limited);
    if (!obj_test_check_status(status, CTOOL_ERR_LIMIT, "limited call alignment object") ||
        ctool_buffer_view(limited).size != 0u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        !obj_test_expect_new_diagnostic(job, diagnostic_count, CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                        "limited call alignment object") ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    if (ctool_buffer_rewind(first, 0u) != CTOOL_OK) {
        goto cleanup;
    }
    diagnostic_count = ctool_job_diagnostic_count(job);
    mark = ctool_arena_mark(ctool_job_arena(job));
    status = ctool_c_emit_object(job, &unit, first);
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_check_status(status, CTOOL_OK, "recovered call alignment object") ||
        first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)second_bytes.size) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        obj_test_unit_snapshot_matches(&snapshot, &unit) == 0) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    obj_test_dispose_unit_snapshot(&snapshot);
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
        (void)puts("call-alignment: ok");
        return 0;
    }
    return 1;
}

static int validate_union_initializer_object(const ctool_elf32_object_t *object) {
    static const ctool_u8 expected_data[] = {0x12u, 0x34u, 0x56u, 0x78u,
                                             0x11u, 0x22u, 0x33u, 0x44u};
    static const ctool_u8 expected_rodata[] = {0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
                                               0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u,
                                               0xefu, 0xbeu, 0xadu, 0xdeu};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *data = obj_test_find_section(object, ".data");
    const ctool_elf32_section_t *rodata = obj_test_find_section(object, ".rodata");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    const ctool_elf32_symbol_t *first = obj_test_find_symbol(object, "first");
    const ctool_elf32_symbol_t *named = obj_test_find_symbol(object, "named");
    const ctool_elf32_symbol_t *states = obj_test_find_symbol(object, "states");
    const ctool_elf32_symbol_t *local = obj_test_find_symbol(object, "local_choice");
    const ctool_elf32_symbol_t *literal = obj_test_find_symbol(object, "literal_choice");
    if (object == NULL || text == NULL || data == NULL || rodata == NULL || rel_text != NULL ||
        first == NULL || named == NULL || states == NULL || local == NULL || literal == NULL ||
        object->relocation_count != 0u || text->relocation_count != 0u ||
        data->contents.size != (ctool_u32)sizeof(expected_data) || data->contents.data == NULL ||
        memcmp(data->contents.data, expected_data, sizeof(expected_data)) != 0 ||
        rodata->contents.size != (ctool_u32)sizeof(expected_rodata) ||
        rodata->contents.data == NULL ||
        memcmp(rodata->contents.data, expected_rodata, sizeof(expected_rodata)) != 0 ||
        first->binding != CTOOL_ELF32_BIND_LOCAL || first->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        first->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        first->section_file_index != data->file_index || first->value != 0u || first->size != 4u ||
        named->binding != CTOOL_ELF32_BIND_LOCAL || named->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        named->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        named->section_file_index != data->file_index || named->value != 4u || named->size != 4u ||
        states->binding != CTOOL_ELF32_BIND_LOCAL || states->type != CTOOL_ELF32_SYMBOL_OBJECT ||
        states->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        states->section_file_index != rodata->file_index || states->value != 0u ||
        states->size != 16u || local->binding != CTOOL_ELF32_BIND_GLOBAL ||
        local->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        local->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        local->section_file_index != text->file_index || local->value != 0u || local->size == 0u ||
        literal->binding != CTOOL_ELF32_BIND_GLOBAL ||
        literal->type != CTOOL_ELF32_SYMBOL_FUNCTION ||
        literal->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        literal->section_file_index != text->file_index || literal->value != local->size ||
        literal->size == 0u || text->contents.size != local->size + literal->size) {
        (void)fprintf(stderr, "union-initializers: ELF object differs\n");
        return 0;
    }
    return 1;
}

int run_union_initializer_object(const char *host_root) {
    static const char source[] =
        "typedef union choice {\n"
        "  unsigned int word;\n"
        "  unsigned char bytes[4];\n"
        "} choice_t;\n"
        "struct state { unsigned int tag; choice_t action; };\n"
        "static choice_t first = {0x78563412u};\n"
        "static choice_t named = {.bytes = {0x11u, 0x22u, 0x33u, 0x44u}};\n"
        "static const struct state states[2] = {\n"
        "  {1u, {0u}},\n"
        "  {2u, {.word = 0xdeadbeefu}},\n"
        "};\n"
        "unsigned int local_choice(unsigned int value) {\n"
        "  choice_t local = {.word = value};\n"
        "  return local.word;\n"
        "}\n"
        "unsigned int literal_choice(unsigned int value) {\n"
        "  return ((choice_t){.word = value}).word;\n"
        "}\n";
    static const char volatile_source[] = "typedef union choice {\n"
                                          "  volatile unsigned int observed;\n"
                                          "  unsigned int word;\n"
                                          "} choice_t;\n"
                                          "unsigned int rejected(unsigned int value) {\n"
                                          "  choice_t local = {.word = value};\n"
                                          "  return local.word;\n"
                                          "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t volatile_unit;
    unit_snapshot_t snapshot;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t bytes;
    ctool_u8 *first_bytes = NULL;
    ctool_u32 first_size = 0u;
    ctool_u32 diagnostics;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&volatile_unit, 0, sizeof(volatile_unit));
    (void)memset(&snapshot, 0, sizeof(snapshot));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/union-initializers.c", source, &unit) ||
        !obj_test_take_unit_snapshot(&unit, &snapshot)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &output);
    if (!obj_test_check_status(status, CTOOL_OK, "union initializer object buffer") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "union initializer object emission")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    first_size = bytes.size;
    first_bytes = (ctool_u8 *)malloc((size_t)first_size);
    if (first_bytes == NULL) {
        goto cleanup;
    }
    (void)memcpy(first_bytes, bytes.data, (size_t)first_size);
    object_source.path.text = ctool_string("/union-initializers.o");
    object_source.contents = bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read union initializer object") ||
        !validate_union_initializer_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    diagnostics = ctool_job_diagnostic_count(job);
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, output,
                                                       "repeat union initializer object")) {
        goto cleanup;
    }
    bytes = ctool_buffer_view(output);
    if (ctool_job_diagnostic_count(job) != diagnostics || bytes.size != first_size ||
        memcmp(bytes.data, first_bytes, (size_t)first_size) != 0) {
        (void)fprintf(stderr, "union-initializers: repeated object is not byte-identical\n");
        goto cleanup;
    }
    if (ctool_buffer_rewind(output, 0u) != CTOOL_OK ||
        !obj_test_parse_source(job, "/volatile-union-initializer.c", volatile_source,
                               &volatile_unit) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &volatile_unit, output, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "volatile union initializer object")) {
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(first_bytes);
    obj_test_dispose_unit_snapshot(&snapshot);
    if (output != (ctool_buffer_t *)0) {
        ctool_buffer_close(output);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("union-initializers: ok");
        return 0;
    }
    return 1;
}
