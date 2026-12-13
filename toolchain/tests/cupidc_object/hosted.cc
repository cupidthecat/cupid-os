/**
 * @file hosted.cc
 * @brief Compile and link hosted adapters and self-hosted tools.
 *
 * Keep each source's extension flags beside the link order for its tool.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "symbolic.h"

static int validate_active_self_host_frontier_objects(const char *host_root, ctool_u32 first_index,
                                                      ctool_u32 past_last_index) {
    static const char *const paths[] = {
        "/toolchain/ctool.cc",     "/toolchain/cupiddis.cc",    "/toolchain/cupidld.cc",
        "/toolchain/cupidobj.cc",  "/toolchain/cupidc_type.cc", "/toolchain/cupidc_pp.cc",
        "/toolchain/cupidc_ir.cc", "/toolchain/cupidc_emit.cc", "/toolchain/cupidc_frontend.cc",
        "/toolchain/cupidasm.cc",  "/toolchain/elf32.cc",       "/toolchain/x86.cc",
        "/kernel/lang/as_elf.cc"};
    static const ctool_u32 expected_functions[] = {
        65u, 27u, 82u, 145u, 53u, 35u,
        20u, 17u, 43u, 15u, 37u, 21u,
        49u
    };
    static const ctool_u32 expected_text_sizes[] = {
        37693u, 65479u, 103007u, 173481u, 61440u, 29745u,
        22072u, 29865u, 23696u, 13760u, 63196u, 17488u,
        71513u
    };
    static const ctool_u32 expected_object_sizes[] = {
        42296u, 75020u, 121976u, 211108u, 72736u, 36300u,
        25048u, 33944u, 32572u, 16864u, 72176u, 70332u,
        79500u
    };
    static const ctool_u32 expected_text_fingerprints[] = {
        0xf1f1b16fu, 0x0527b2bfu, 0xff264bd8u, 0x511691a9u, 0x04d74716u, 0x8e5020d6u,
        0xa262a9a5u, 0x90787215u, 0x1e2f3ddfu, 0xf3928866u, 0xf99451a0u, 0x7cd02ddeu,
        0x6c661d95u
    };
    ctool_u32 index;
    int all_matched = 1;
    if (first_index > past_last_index ||
        past_last_index > (ctool_u32)(sizeof(paths) / sizeof(paths[0]))) {
        (void)fprintf(stderr, "self-host frontier range is invalid\n");
        return 0;
    }
    for (index = first_index; index < past_last_index; index++) {
        ctool_host_adapter_t adapter;
        ctool_limits_t limits = ctool_default_limits();
        ctool_job_config_t config;
        ctool_job_t *job = NULL;
        ctool_buffer_t *first = NULL;
        ctool_buffer_t *second = NULL;
        ctool_path_t path;
        ctool_source_t source;
        ctool_c_pp_macro_action_t pointer_width;
        ctool_c_pp_include_root_t include_roots[2];
        ctool_c_pp_request_t pp_request;
        ctool_c_pp_result_t tape;
        ctool_c_parse_request_t parse_request;
        ctool_c_translation_unit_t unit;
        ctool_source_t object_source;
        ctool_elf32_object_t object;
        const ctool_elf32_section_t *text = NULL;
        ctool_bytes_t first_bytes;
        ctool_bytes_t second_bytes;
        ctool_status_t status;
        int failed = 1;
        int inventory_matches = 0;
        int outputs_match = 0;
        limits.arena_bytes = 256u * 1024u * 1024u;
        status = ctool_host_adapter_init(&adapter, host_root);
        if (status != CTOOL_OK) {
            (void)fprintf(stderr, "%s: frontier host adapter failed: %s\n", paths[index],
                          ctool_status_name(status));
            return 0;
        }
        config = ctool_host_job_config(&adapter, limits);
        status = ctool_job_open(&config, &job);
        if (status != CTOOL_OK) {
            (void)fprintf(stderr, "%s: frontier job open failed: %s\n", paths[index],
                          ctool_status_name(status));
            return 0;
        }
        path.text = ctool_string(paths[index]);
        (void)memset(&source, 0xa5, sizeof(source));
        status = ctool_job_load_source(job, &path, &source);
        (void)memset(&pointer_width, 0, sizeof(pointer_width));
        pointer_width.kind = CTOOL_C_PP_MACRO_DEFINE;
        pointer_width.name = ctool_string("__SIZEOF_POINTER__");
        pointer_width.replacement = ctool_string("8");
        (void)memset(include_roots, 0, sizeof(include_roots));
        include_roots[0].directory.text = ctool_string("/toolchain");
        include_roots[0].forms = CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE;
        include_roots[1].directory.text = ctool_string("/kernel/lang");
        include_roots[1].forms = CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE;
        (void)memset(&pp_request, 0, sizeof(pp_request));
        pp_request.mode = CTOOL_C_PP_MODE_C11;
        pp_request.hosted_environment = CTOOL_TRUE;
        pp_request.include_roots = include_roots;
        pp_request.include_root_count =
            index + 1u == (ctool_u32)(sizeof(paths) / sizeof(paths[0])) ? 2u : 1u;
        pp_request.macro_actions = &pointer_width;
        pp_request.macro_action_count = 1u;
        (void)memset(&tape, 0xa5, sizeof(tape));
        if (status == CTOOL_OK) {
            status = ctool_c_preprocess(job, &source, &pp_request, &tape);
        }
        (void)memset(&parse_request, 0, sizeof(parse_request));
        parse_request.mode = CTOOL_C_PP_MODE_C11;
        (void)memset(&unit, 0xa5, sizeof(unit));
        if (status == CTOOL_OK) {
            status = ctool_c_parse(job, &tape, &parse_request, &unit);
        }
        if (status == CTOOL_OK) {
            status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
        }
        if (status == CTOOL_OK) {
            status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
        }
        if (status == CTOOL_OK &&
            obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                          "active self-host frontier object") &&
            obj_test_expect_object_success_preserves_unit(
                job, &unit, second, "repeat active self-host frontier object")) {
            first_bytes = ctool_buffer_view(first);
            second_bytes = ctool_buffer_view(second);
            outputs_match =
                first_bytes.size == second_bytes.size &&
                memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) == 0;
            object_source.path.text = ctool_string("/active-frontier.o");
            object_source.contents = first_bytes;
            (void)memset(&object, 0xa5, sizeof(object));
            status = ctool_elf32_read(job, &object_source, &object);
            text = status == CTOOL_OK ? obj_test_find_section(&object, ".text") : NULL;
            inventory_matches =
                status == CTOOL_OK && text != NULL &&
                unit.function_definition_count == expected_functions[index] &&
                text->contents.size == expected_text_sizes[index] &&
                first_bytes.size == expected_object_sizes[index] &&
                structure_text_fingerprint(text->contents) == expected_text_fingerprints[index];
            if (outputs_match != 0 && inventory_matches != 0) {
                failed = 0;
            }
        }
        if (failed != 0) {
            if (outputs_match == 0 && first != NULL && second != NULL) {
                (void)fprintf(stderr,
                              "%s: active self-host frontier object repeats differ: "
                              "first=%u second=%u\n",
                              paths[index], ctool_buffer_view(first).size,
                              ctool_buffer_view(second).size);
            }
            (void)fprintf(stderr,
                          "%s: active self-host frontier object differs: %s "
                          "functions=%u text=%u object=%u fingerprint=%08x\n",
                          paths[index], ctool_status_name(status), unit.function_definition_count,
                          text == NULL ? 0u : text->contents.size,
                          first == NULL ? 0u : ctool_buffer_view(first).size,
                          text == NULL ? 0u : structure_text_fingerprint(text->contents));
            (void)ctool_job_render_diagnostics(job);
        }
        if (second != NULL) {
            ctool_buffer_close(second);
        }
        if (first != NULL) {
            ctool_buffer_close(first);
        }
        ctool_job_close(job);
        if (failed != 0) {
            all_matched = 0;
        }
    }
    return all_matched;
}

typedef struct {
    ctool_c_pp_macro_action_t pointer_width;
    ctool_c_pp_include_root_t include_roots[2];
    ctool_c_pp_request_t request;
} hosted_i386_profile_t;

static void init_hosted_i386_profile(hosted_i386_profile_t *profile) {
    (void)memset(profile, 0, sizeof(*profile));
    profile->pointer_width.kind = CTOOL_C_PP_MACRO_DEFINE;
    profile->pointer_width.name = ctool_string("__SIZEOF_POINTER__");
    profile->pointer_width.replacement = ctool_string("4");
    profile->include_roots[0].directory.text = ctool_string("/toolchain");
    profile->include_roots[0].forms = CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE;
    profile->include_roots[1].directory.text = ctool_string("/toolchain/hosted/i386-linux/include");
    profile->include_roots[1].forms = CTOOL_C_PP_INCLUDE_ANGLE;
    profile->request.mode = CTOOL_C_PP_MODE_C11;
    profile->request.hosted_environment = CTOOL_TRUE;
    profile->request.include_roots = profile->include_roots;
    profile->request.include_root_count = 2u;
    profile->request.macro_actions = &profile->pointer_width;
    profile->request.macro_action_count = 1u;
}

static int validate_hosted_adapter_link_inventory(
    const ctool_elf32_object_t *object, const ctool_elf32_section_t *text,
    const char *const *expected_undefined, ctool_u32 expected_undefined_count,
    ctool_u32 expected_symbol_count, ctool_u32 expected_relocation_count,
    ctool_u32 expected_pc32_count, ctool_u32 expected_absolute_count) {
    const ctool_elf32_section_t *rel_text;
    ctool_u32 undefined_count = 0u;
    ctool_u32 pc32_count = 0u;
    ctool_u32 absolute_count = 0u;
    ctool_u32 index;
    if (object == NULL || text == NULL || expected_undefined == NULL || object->symbols == NULL ||
        object->relocations == NULL || object->symbol_count != expected_symbol_count ||
        object->relocation_count != expected_relocation_count ||
        text->relocation_count != expected_relocation_count) {
        return 0;
    }
    rel_text = obj_test_find_section(object, ".rel.text");
    if (rel_text == NULL) {
        return 0;
    }
    for (index = 0u; index < object->symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &object->symbols[index];
        if (symbol->placement == CTOOL_ELF32_SYMBOL_UNDEFINED && symbol->name.size != 0u) {
            if (symbol->binding != CTOOL_ELF32_BIND_GLOBAL ||
                symbol->visibility != CTOOL_ELF32_VIS_DEFAULT ||
                (symbol->type != CTOOL_ELF32_SYMBOL_FUNCTION &&
                 symbol->type != CTOOL_ELF32_SYMBOL_OBJECT)) {
                return 0;
            }
            undefined_count++;
        }
    }
    if (undefined_count != expected_undefined_count) {
        return 0;
    }
    for (index = 0u; index < expected_undefined_count; index++) {
        const ctool_elf32_symbol_t *symbol =
            obj_test_find_symbol(object, expected_undefined[index]);
        if (symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_UNDEFINED) {
            return 0;
        }
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        const ctool_elf32_symbol_t *target =
            obj_test_find_symbol_file_index(object, relocation->symbol_file_index);
        if (target == NULL || relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->entry_index != index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->addend_known != CTOOL_TRUE || relocation->offset > text->contents.size ||
            4u > text->contents.size - relocation->offset) {
            return 0;
        }
        if (relocation->type == CTOOL_ELF32_R_386_PC32 && relocation->addend == -4) {
            pc32_count++;
        } else if (relocation->type == CTOOL_ELF32_R_386_32 && relocation->addend == 0) {
            absolute_count++;
        } else {
            return 0;
        }
    }
    if (pc32_count != expected_pc32_count || absolute_count != expected_absolute_count) {
        (void)fprintf(stderr, "hosted adapter relocation inventory differs: pc32=%u absolute=%u\n",
                      (unsigned int)pc32_count, (unsigned int)absolute_count);
        return 0;
    }
    return 1;
}

typedef struct {
    const char *path;
    ctool_u32 function_count;
    ctool_u32 text_size;
    ctool_u32 object_size;
    ctool_u32 text_fingerprint;
    const char *const *undefined_names;
    ctool_u32 undefined_count;
    ctool_u32 symbol_count;
    ctool_u32 relocation_count;
    ctool_u32 pc32_count;
    ctool_u32 absolute_count;
} hosted_adapter_case_t;

int run_self_host_hosted_adapters(const char *host_root) {
    static const char *const ctool_host_undefined[] = {
        "__errno_location", "stderr", "fopen", "fclose", "fseek", "ftell", "fread",
        "fwrite",           "malloc", "free"};
    static const char *const cupidasm_undefined[] = {"ctool_string",
                                                     "ctool_bytes",
                                                     "ctool_default_limits",
                                                     "ctool_status_name",
                                                     "ctool_buffer_close",
                                                     "ctool_path_root",
                                                     "ctool_path_resolve",
                                                     "ctool_job_open",
                                                     "ctool_job_close",
                                                     "ctool_job_arena",
                                                     "ctool_job_open_buffer",
                                                     "ctool_job_load_source",
                                                     "ctool_job_diagnostic_count",
                                                     "ctool_job_render_diagnostics",
                                                     "ctool_host_adapter_init",
                                                     "ctool_host_job_config",
                                                     "ctool_asm_assemble",
                                                     "cupid_linux_syscall1",
                                                     "cupid_linux_syscall2",
                                                     "cupid_linux_syscall3",
                                                     "stdout",
                                                     "stderr",
                                                     "fopen",
                                                     "fclose",
                                                     "fflush",
                                                     "ferror",
                                                     "fprintf",
                                                     "fseek",
                                                     "ftell",
                                                     "fread",
                                                     "fwrite",
                                                     "malloc",
                                                     "free",
                                                     "memcpy",
                                                     "memcmp",
                                                     "memset",
                                                     "strcmp",
                                                     "strncmp",
                                                     "strlen",
                                                     "__errno_location",
                                                     "getcwd"};
    static const char *const cupiddis_undefined[] = {"ctool_string",
                                                     "ctool_bytes",
                                                     "ctool_default_limits",
                                                     "ctool_status_name",
                                                     "ctool_path_root",
                                                     "ctool_path_resolve",
                                                     "ctool_job_open",
                                                     "ctool_job_close",
                                                     "ctool_job_arena",
                                                     "ctool_job_load_source",
                                                     "ctool_job_emit",
                                                     "ctool_job_diagnostic_count",
                                                     "ctool_job_render_diagnostics",
                                                     "ctool_host_adapter_init",
                                                     "ctool_host_job_config",
                                                     "ctool_x86_decoder_prepare",
                                                     "ctool_dis_inspect",
                                                     "ctool_dis_inspect_indexed",
                                                     "ctool_dis_parse_raw_map",
                                                     "ctool_dis_render",
                                                     "stdout",
                                                     "stderr",
                                                     "fopen",
                                                     "fclose",
                                                     "fflush",
                                                     "ferror",
                                                     "fprintf",
                                                     "fseek",
                                                     "ftell",
                                                     "fread",
                                                     "fwrite",
                                                     "malloc",
                                                     "realloc",
                                                     "free",
                                                     "memcpy",
                                                     "memset",
                                                     "strchr",
                                                     "strcmp",
                                                     "strncmp",
                                                     "strlen"};
    static const hosted_adapter_case_t cases[] = {
        {"/toolchain/ctool_host.cc", 11u, 4918u, 6340u, 0x4f3466afu, ctool_host_undefined, 10u, 25u,
         38u, 28u, 10u},
        {"/toolchain/cupidasm_main.cc", 47u, 44287u, 52544u, 0x4c41be2bu, cupidasm_undefined, 41u,
         127u, 368u, 319u, 49u},
        {"/toolchain/cupiddis_main.cc", 21u, 29422u, 37844u, 0x820cd395u, cupiddis_undefined, 40u,
         117u, 256u, 177u, 79u}};
    ctool_u32 index;
    for (index = 0u; index < (ctool_u32)(sizeof(cases) / sizeof(cases[0])); index++) {
        const hosted_adapter_case_t *adapter_case = &cases[index];
        ctool_host_adapter_t adapter;
        ctool_limits_t limits = ctool_default_limits();
        ctool_job_config_t config;
        ctool_job_t *job = NULL;
        ctool_buffer_t *first = NULL;
        ctool_buffer_t *second = NULL;
        ctool_path_t path;
        ctool_source_t source;
        hosted_i386_profile_t profile;
        ctool_c_pp_result_t tape;
        ctool_c_parse_request_t parse_request;
        ctool_c_translation_unit_t unit;
        ctool_source_t object_source;
        ctool_elf32_object_t object;
        const ctool_elf32_section_t *text = NULL;
        ctool_bytes_t first_bytes;
        ctool_bytes_t second_bytes;
        ctool_status_t status;
        int failed = 1;
        limits.arena_bytes = 256u * 1024u * 1024u;
        status = ctool_host_adapter_init(&adapter, host_root);
        if (status != CTOOL_OK) {
            (void)fprintf(stderr, "%s: hosted adapter host setup failed: %s\n", adapter_case->path,
                          ctool_status_name(status));
            return 1;
        }
        config = ctool_host_job_config(&adapter, limits);
        status = ctool_job_open(&config, &job);
        if (status != CTOOL_OK) {
            (void)fprintf(stderr, "%s: hosted adapter job open failed: %s\n", adapter_case->path,
                          ctool_status_name(status));
            return 1;
        }
        path.text = ctool_string(adapter_case->path);
        (void)memset(&source, 0xa5, sizeof(source));
        status = ctool_job_load_source(job, &path, &source);
        init_hosted_i386_profile(&profile);
        (void)memset(&tape, 0xa5, sizeof(tape));
        if (status == CTOOL_OK) {
            status = ctool_c_preprocess(job, &source, &profile.request, &tape);
        }
        (void)memset(&parse_request, 0, sizeof(parse_request));
        parse_request.mode = CTOOL_C_PP_MODE_C11;
        (void)memset(&unit, 0xa5, sizeof(unit));
        if (status == CTOOL_OK) {
            status = ctool_c_parse(job, &tape, &parse_request, &unit);
        }
        if (status == CTOOL_OK) {
            status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
        }
        if (status == CTOOL_OK) {
            status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
        }
        if (status == CTOOL_OK &&
            obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                          "hosted adapter object") &&
            obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                          "repeat hosted adapter object")) {
            first_bytes = ctool_buffer_view(first);
            second_bytes = ctool_buffer_view(second);
            object_source.path.text = ctool_string("/hosted-adapter.o");
            object_source.contents = first_bytes;
            (void)memset(&object, 0xa5, sizeof(object));
            status = ctool_elf32_read(job, &object_source, &object);
            text = status == CTOOL_OK ? obj_test_find_section(&object, ".text") : NULL;
            if (status == CTOOL_OK && text != NULL &&
                unit.function_definition_count == adapter_case->function_count &&
                text->contents.size == adapter_case->text_size &&
                first_bytes.size == adapter_case->object_size &&
                structure_text_fingerprint(text->contents) == adapter_case->text_fingerprint &&
                validate_hosted_adapter_link_inventory(
                    &object, text, adapter_case->undefined_names, adapter_case->undefined_count,
                    adapter_case->symbol_count, adapter_case->relocation_count,
                    adapter_case->pc32_count, adapter_case->absolute_count) &&
                first_bytes.size == second_bytes.size &&
                memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) == 0) {
                failed = 0;
            }
        }
        if (failed != 0) {
            (void)fprintf(stderr,
                          "%s: hosted adapter object differs: %s functions=%u "
                          "text=%u object=%u fingerprint=%08x symbols=%u "
                          "relocations=%u\n",
                          adapter_case->path, ctool_status_name(status),
                          unit.function_definition_count, text == NULL ? 0u : text->contents.size,
                          first == NULL ? 0u : ctool_buffer_view(first).size,
                          text == NULL ? 0u : structure_text_fingerprint(text->contents),
                          status == CTOOL_OK ? object.symbol_count : 0u,
                          status == CTOOL_OK ? object.relocation_count : 0u);
            (void)ctool_job_render_diagnostics(job);
        }
        if (second != NULL) {
            ctool_buffer_close(second);
        }
        if (first != NULL) {
            ctool_buffer_close(first);
        }
        ctool_job_close(job);
        if (failed != 0) {
            return 1;
        }
    }
    (void)puts("self-host-hosted-adapters: ok");
    return 0;
}

int run_self_host_hosted_profile_errors(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_limits_t limits = ctool_default_limits();
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_path_t path;
    ctool_source_t source;
    hosted_i386_profile_t profile;
    ctool_c_pp_result_t tape;
    ctool_arena_mark_t mark;
    const ctool_diagnostic_t *diagnostic;
    ctool_status_t status;
    int failed = 1;
    limits.arena_bytes = 256u * 1024u * 1024u;
    status = ctool_host_adapter_init(&adapter, host_root);
    if (status != CTOOL_OK) {
        return 1;
    }
    config = ctool_host_job_config(&adapter, limits);
    status = ctool_job_open(&config, &job);
    if (status != CTOOL_OK) {
        return 1;
    }
    path.text = ctool_string("/toolchain/ctool_host.cc");
    (void)memset(&source, 0xa5, sizeof(source));
    status = ctool_job_load_source(job, &path, &source);
    init_hosted_i386_profile(&profile);
    profile.request.include_root_count = 1u;
    mark = ctool_arena_mark(ctool_job_arena(job));
    (void)memset(&tape, 0xa5, sizeof(tape));
    if (status == CTOOL_OK) {
        status = ctool_c_preprocess(job, &source, &profile.request, &tape);
    }
    diagnostic = ctool_job_diagnostic(job, 0u);
    if (status != CTOOL_ERR_NOT_FOUND || tape.tokens != NULL || tape.token_count != 0u ||
        ctool_job_diagnostic_count(job) != 1u || diagnostic == NULL ||
        diagnostic->code != CTOOL_C_PP_DIAG_INCLUDE_NOT_FOUND ||
        obj_test_string_equal(diagnostic->path, "/toolchain/ctool_host.cc") == 0 ||
        diagnostic->line != 11u || diagnostic->column != 1u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "hosted profile missing-root failure differs\n");
        goto cleanup;
    }
    profile.request.include_root_count = 2u;
    profile.request.macro_action_count = 0u;
    (void)memset(&tape, 0xa5, sizeof(tape));
    status = ctool_c_preprocess(job, &source, &profile.request, &tape);
    diagnostic = ctool_job_diagnostic(job, 1u);
    if (status != CTOOL_ERR_INPUT || tape.tokens != NULL || tape.token_count != 0u ||
        ctool_job_diagnostic_count(job) != 2u || diagnostic == NULL ||
        diagnostic->code != CTOOL_C_PP_DIAG_ERROR_DIRECTIVE ||
        obj_test_string_equal(diagnostic->path,
                              "/toolchain/hosted/i386-linux/include/cupid_host_abi.h") == 0 ||
        diagnostic->line != 13u || diagnostic->column != 1u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "hosted profile missing-pointer failure differs\n");
        goto cleanup;
    }
    profile.request.macro_action_count = 1u;
    profile.pointer_width.replacement = ctool_string("8");
    (void)memset(&tape, 0xa5, sizeof(tape));
    status = ctool_c_preprocess(job, &source, &profile.request, &tape);
    diagnostic = ctool_job_diagnostic(job, 2u);
    if (status != CTOOL_ERR_INPUT || tape.tokens != NULL || tape.token_count != 0u ||
        ctool_job_diagnostic_count(job) != 3u || diagnostic == NULL ||
        diagnostic->code != CTOOL_C_PP_DIAG_ERROR_DIRECTIVE ||
        obj_test_string_equal(diagnostic->path,
                              "/toolchain/hosted/i386-linux/include/cupid_host_abi.h") == 0 ||
        diagnostic->line != 13u || diagnostic->column != 1u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "hosted profile pointer failure differs\n");
        goto cleanup;
    }
    profile.pointer_width.replacement = ctool_string("4");
    (void)memset(&tape, 0xa5, sizeof(tape));
    status = ctool_c_preprocess(job, &source, &profile.request, &tape);
    if (status != CTOOL_OK || tape.tokens == NULL || tape.token_count == 0u ||
        ctool_job_diagnostic_count(job) != 3u) {
        (void)fprintf(stderr, "hosted profile same-job recovery differs\n");
        goto cleanup;
    }
    failed = 0;

cleanup:
    if (failed != 0) {
        (void)ctool_job_render_diagnostics(job);
    }
    ctool_job_close(job);
    if (failed == 0) {
        (void)puts("self-host-hosted-profile-errors: ok");
    }
    return failed;
}

static ctool_status_t emit_hosted_i386_source_with_extensions(ctool_job_t *job,
                                                              const ctool_source_t *source,
                                                              const hosted_i386_profile_t *profile,
                                                              ctool_bool gnu_extensions,
                                                              ctool_buffer_t *output) {
    ctool_c_pp_request_t pp_request;
    ctool_c_pp_result_t tape;
    ctool_c_parse_request_t parse_request;
    ctool_c_translation_unit_t unit;
    ctool_status_t status;
    pp_request = profile->request;
    pp_request.gnu_extensions = gnu_extensions;
    (void)memset(&tape, 0, sizeof(tape));
    status = ctool_c_preprocess(job, source, &pp_request, &tape);
    (void)memset(&parse_request, 0, sizeof(parse_request));
    parse_request.mode = CTOOL_C_PP_MODE_C11;
    parse_request.gnu_extensions = gnu_extensions;
    (void)memset(&unit, 0, sizeof(unit));
    if (status == CTOOL_OK) {
        status = ctool_c_parse(job, &tape, &parse_request, &unit);
    }
    if (status == CTOOL_OK) {
        status = ctool_c_emit_object(job, &unit, output);
    }
    return status;
}

static ctool_status_t emit_hosted_i386_source(ctool_job_t *job, const ctool_source_t *source,
                                              const hosted_i386_profile_t *profile,
                                              ctool_buffer_t *output) {
    return emit_hosted_i386_source_with_extensions(job, source, profile, CTOOL_FALSE, output);
}

static int write_native_bytes(const char *path, ctool_bytes_t bytes) {
    FILE *file;
    size_t written;
#if defined(_WIN32)
    file = NULL;
    if (fopen_s(&file, path, "wb") != 0) {
        return 0;
    }
#else
    file = fopen(path, "wb");
#endif
    if (file == NULL) {
        return 0;
    }
    written = fwrite(bytes.data, 1u, (size_t)bytes.size, file);
    if (written != (size_t)bytes.size || fclose(file) != 0) {
        if (written != (size_t)bytes.size) {
            (void)fclose(file);
        }
        return 0;
    }
    return 1;
}

static int linked_image_has_no_undefined_symbols(const ctool_elf32_object_t *image) {
    ctool_u32 index;
    for (index = 0u; index < image->symbol_count; index++) {
        const ctool_elf32_symbol_t *symbol = &image->symbols[index];
        if (symbol->name.size != 0u && symbol->placement == CTOOL_ELF32_SYMBOL_UNDEFINED) {
            return 0;
        }
    }
    return 1;
}

static int linked_image_defines_symbols(const ctool_elf32_object_t *image, const char *const *names,
                                        ctool_u32 name_count) {
    ctool_u32 index;
    for (index = 0u; index < name_count; index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(image, names[index]);
        if (symbol == NULL || symbol->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
            symbol->binding != CTOOL_ELF32_BIND_GLOBAL) {
            return 0;
        }
    }
    return 1;
}

typedef enum { HOST_TOOL_SOURCE_C = 0, HOST_TOOL_SOURCE_ASSEMBLY } host_tool_source_kind_t;

typedef struct {
    const char *source_path;
    const char *object_path;
    host_tool_source_kind_t kind;
    ctool_bool gnu_extensions;
} host_tool_source_case_t;

static int link_result_is_empty(const ctool_ld_result_t *result) {
    return result->bytes == 0u && result->entry == 0u && result->load_address == 0u &&
                   result->loaded_end == 0u && result->memory_end == 0u &&
                   result->output_section_count == 0u && result->resolved_symbol_count == 0u &&
                   result->applied_relocation_count == 0u && result->imported_symbol_count == 0u &&
                   result->imported_library_count == 0u
               ? 1
               : 0;
}

static int linked_host_tool_is_complete(ctool_job_t *job, const char *name, const char *tool_symbol,
                                        ctool_bytes_t bytes, const ctool_ld_result_t *result) {
    static const char *const common_symbols[] = {"_start",
                                                 "main",
                                                 "cupid_linux_syscall1",
                                                 "cupid_linux_syscall2",
                                                 "cupid_linux_syscall3",
                                                 "__errno_location",
                                                 "fopen",
                                                 "fwrite",
                                                 "malloc",
                                                 "free",
                                                 "memcmp"};
    ctool_source_t source;
    ctool_elf32_object_t image;
    const ctool_elf32_symbol_t *entry;
    ctool_status_t status;
    source.path.text = ctool_string(name);
    source.contents = bytes;
    (void)memset(&image, 0, sizeof(image));
    status = ctool_elf32_read(job, &source, &image);
    entry = status == CTOOL_OK ? obj_test_find_symbol(&image, "_start") : NULL;
    if (status != CTOOL_OK || image.file_type != CTOOL_ELF32_ET_EXEC || bytes.size == 0u ||
        result->bytes != bytes.size || result->entry != 0x08048000u ||
        result->load_address != 0x08048000u || result->loaded_end <= result->load_address ||
        result->memory_end < result->loaded_end || result->output_section_count == 0u ||
        result->resolved_symbol_count == 0u || result->applied_relocation_count == 0u ||
        result->imported_symbol_count != 0u || result->imported_library_count != 0u ||
        image.entry_point != result->entry || image.program_header_count == 0u ||
        image.section_count <= result->output_section_count ||
        image.symbol_count != result->resolved_symbol_count + 1u || image.relocation_count != 0u ||
        linked_image_has_no_undefined_symbols(&image) == 0 ||
        linked_image_defines_symbols(
            &image, common_symbols,
            (ctool_u32)(sizeof(common_symbols) / sizeof(common_symbols[0]))) == 0 ||
        obj_test_find_symbol(&image, tool_symbol) == NULL || entry == NULL ||
        entry->placement != CTOOL_ELF32_SYMBOL_DEFINED || entry->value != result->entry) {
        (void)fprintf(stderr,
                      "%s is not a complete static i386 tool: %s bytes=%u "
                      "entry=%x symbols=%u relocations=%u\n",
                      name, ctool_status_name(status), result->bytes, result->entry,
                      result->resolved_symbol_count, result->applied_relocation_count);
        return 0;
    }
    return 1;
}

static int link_host_tool(ctool_job_t *job, ctool_u32 output_limit,
                          const host_tool_source_case_t *source_cases, ctool_u32 source_count,
                          ctool_buffer_t *const *compiled_objects, const char *const *object_names,
                          ctool_u32 object_count, const char *image_name, const char *tool_symbol,
                          const char *output_path) {
    ctool_source_t objects[128];
    ctool_buffer_t *first_image = NULL;
    ctool_buffer_t *repeat_image = NULL;
    ctool_buffer_t *recovery_image = NULL;
    ctool_ld_request_t request;
    ctool_ld_result_t first_result;
    ctool_ld_result_t repeat_result;
    ctool_ld_result_t failure_result;
    ctool_ld_result_t recovery_result;
    ctool_arena_mark_t mark;
    const ctool_diagnostic_t *diagnostic;
    ctool_bytes_t first_bytes;
    ctool_bytes_t repeat_bytes;
    ctool_u32 diagnostic_count;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    if (job == NULL || source_cases == NULL || compiled_objects == NULL || object_names == NULL ||
        object_count < 2u || object_count > (ctool_u32)(sizeof(objects) / sizeof(objects[0])) ||
        image_name == NULL || tool_symbol == NULL || output_path == NULL) {
        return 0;
    }
    status = ctool_job_open_buffer(job, 4096u, output_limit, &first_image);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, output_limit, &repeat_image);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, output_limit, &recovery_image);
    }
    if (status != CTOOL_OK) {
        (void)fprintf(stderr, "%s link buffers could not be opened: %s\n", image_name,
                      ctool_status_name(status));
        goto cleanup;
    }
    (void)memset(objects, 0, sizeof(objects));
    for (index = 0u; index < object_count; index++) {
        ctool_u32 source_index;
        for (source_index = 0u; source_index < source_count; source_index++) {
            const char *basename = strrchr(source_cases[source_index].object_path, '/');
            if (basename != NULL && strcmp(basename + 1, object_names[index]) == 0) {
                break;
            }
        }
        if (source_index == source_count) {
            (void)fprintf(stderr, "%s: missing link input %s\n", image_name, object_names[index]);
            goto cleanup;
        }
        objects[index].path.text = ctool_string(source_cases[source_index].object_path);
        objects[index].contents = ctool_buffer_view(compiled_objects[source_index]);
    }
    (void)memset(&request, 0, sizeof(request));
    request.objects = objects;
    request.object_count = object_count;
    request.image_kind = CTOOL_LD_IMAGE_ELF32;
    request.layout.kind = CTOOL_LD_LAYOUT_FIXED_TEXT;
    request.layout.as.fixed_text.base_address = 0x08048000u;
    request.layout.as.fixed_text.entry_symbol = ctool_string("_start");
    request.maximum_image_span = 16u * 1024u * 1024u;
    mark = ctool_arena_mark(ctool_job_arena(job));
    (void)memset(&first_result, 0xa5, sizeof(first_result));
    status = ctool_ld_link(job, &request, first_image, &first_result);
    (void)memset(&repeat_result, 0xa5, sizeof(repeat_result));
    if (status == CTOOL_OK) {
        status = ctool_ld_link(job, &request, repeat_image, &repeat_result);
    }
    first_bytes = ctool_buffer_view(first_image);
    repeat_bytes = ctool_buffer_view(repeat_image);
    if (status != CTOOL_OK ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        first_bytes.size == 0u || first_bytes.size != repeat_bytes.size ||
        memcmp(first_bytes.data, repeat_bytes.data, (size_t)first_bytes.size) != 0 ||
        memcmp(&first_result, &repeat_result, sizeof(first_result)) != 0) {
        (void)fprintf(stderr, "%s did not repeat the same link in one job: %s\n", image_name,
                      ctool_status_name(status));
        goto cleanup;
    }

    diagnostic_count = ctool_job_diagnostic_count(job);
    request.object_count = object_count - 1u;
    (void)memset(&failure_result, 0xa5, sizeof(failure_result));
    status = ctool_ld_link(job, &request, recovery_image, &failure_result);
    diagnostic = ctool_job_diagnostic(job, diagnostic_count);
    if (status != CTOOL_ERR_INPUT || ctool_buffer_view(recovery_image).size != 0u ||
        link_result_is_empty(&failure_result) == 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count + 1u || diagnostic == NULL ||
        diagnostic->code != CTOOL_LD_DIAG_UNDEFINED_SYMBOL ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "%s did not reject a missing runtime object cleanly\n", image_name);
        goto cleanup;
    }
    request.object_count = object_count;
    (void)memset(&recovery_result, 0xa5, sizeof(recovery_result));
    status = ctool_ld_link(job, &request, recovery_image, &recovery_result);
    if (status != CTOOL_OK || ctool_buffer_view(recovery_image).size != first_bytes.size ||
        memcmp(ctool_buffer_view(recovery_image).data, first_bytes.data,
               (size_t)first_bytes.size) != 0 ||
        memcmp(&recovery_result, &first_result, sizeof(first_result)) != 0 ||
        ctool_job_diagnostic_count(job) != diagnostic_count + 1u ||
        obj_test_arena_marks_equal(mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "%s did not recover the successful link in one job\n", image_name);
        goto cleanup;
    }
    if (linked_host_tool_is_complete(job, image_name, tool_symbol, first_bytes, &first_result) ==
            0 ||
        write_native_bytes(output_path, first_bytes) == 0) {
        (void)fprintf(stderr, "%s could not be published at %s\n", image_name, output_path);
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (recovery_image != NULL) {
        ctool_buffer_close(recovery_image);
    }
    if (repeat_image != NULL) {
        ctool_buffer_close(repeat_image);
    }
    if (first_image != NULL) {
        ctool_buffer_close(first_image);
    }
    return passed;
}

int run_self_host_link_tools(const char *host_root, const char *cupidasm_output,
                             const char *cupiddis_output, const char *cupidld_output,
                             const char *cupidobj_output, const char *cupidc_output,
                             const char *cupidbuild_output, const char *runtime_output) {
    static const host_tool_source_case_t source_cases[] = {
        {"/toolchain/hosted/i386-linux/start.asm", "/toolchain/hosted/i386-linux/start.o",
         HOST_TOOL_SOURCE_ASSEMBLY, CTOOL_FALSE},
        {"/toolchain/hosted/i386-linux/runtime.cc", "/toolchain/hosted/i386-linux/runtime.o",
         HOST_TOOL_SOURCE_C, CTOOL_TRUE},
        {"/toolchain/ctool.cc", "/toolchain/ctool.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/ctool_host.cc", "/toolchain/ctool_host.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/elf32.cc", "/toolchain/elf32.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/x86.cc", "/toolchain/x86.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/x86_decode.cc", "/toolchain/x86_decode.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/x86_encode.cc", "/toolchain/x86_encode.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm.cc", "/toolchain/cupidasm.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_elf.cc", "/toolchain/cupidasm_elf.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_expr.cc", "/toolchain/cupidasm_expr.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_layout.cc", "/toolchain/cupidasm_layout.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_lex.cc", "/toolchain/cupidasm_lex.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_parse.cc", "/toolchain/cupidasm_parse.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_raw.cc", "/toolchain/cupidasm_raw.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidasm_main.cc", "/toolchain/cupidasm_main.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupiddis.cc", "/toolchain/cupiddis.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_order.cc", "/toolchain/cupiddis_order.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_policy.cc", "/toolchain/cupiddis_policy.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_raw.cc", "/toolchain/cupiddis_raw.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_render_code.cc", "/toolchain/cupiddis_render_code.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_render_metadata.cc", "/toolchain/cupiddis_render_metadata.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupiddis_main.cc", "/toolchain/cupiddis_main.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidobj.cc", "/toolchain/cupidobj.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidobj_main.cc", "/toolchain/cupidobj_main.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidld.cc", "/toolchain/cupidld.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidld_main.cc", "/toolchain/cupidld_main.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/tests/hosted_i386_runtime_contract.cc",
         "/toolchain/tests/hosted_i386_runtime_contract.o", HOST_TOOL_SOURCE_C, CTOOL_TRUE},
        {"/toolchain/cupidc_pp.cc", "/toolchain/cupidc_pp.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_pp_lex.cc", "/toolchain/cupidc_pp_lex.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_pp_expand.cc", "/toolchain/cupidc_pp_expand.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_pp_condition.cc", "/toolchain/cupidc_pp_condition.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_pp_directives.cc", "/toolchain/cupidc_pp_directives.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_type.cc", "/toolchain/cupidc_type.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend.cc", "/toolchain/cupidc_frontend.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_addresses.cc", "/toolchain/cupidc_frontend_addresses.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_assembly_operands.cc", "/toolchain/cupidc_frontend_assembly_operands.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_assembly_validation.cc", "/toolchain/cupidc_frontend_assembly_validation.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_attributes.cc", "/toolchain/cupidc_frontend_attributes.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_bindings.cc", "/toolchain/cupidc_frontend_bindings.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_composite.cc", "/toolchain/cupidc_frontend_composite.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_constant_expression.cc", "/toolchain/cupidc_frontend_constant_expression.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_conversions.cc", "/toolchain/cupidc_frontend_conversions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_declarations.cc", "/toolchain/cupidc_frontend_declarations.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_declarators.cc", "/toolchain/cupidc_frontend_declarators.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_definitions.cc", "/toolchain/cupidc_frontend_definitions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_floating_constants.cc", "/toolchain/cupidc_frontend_floating_constants.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_initializers.cc", "/toolchain/cupidc_frontend_initializers.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_layout_queries.cc", "/toolchain/cupidc_frontend_layout_queries.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_literals.cc", "/toolchain/cupidc_frontend_literals.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_operators.cc", "/toolchain/cupidc_frontend_operators.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_postfix.cc", "/toolchain/cupidc_frontend_postfix.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_publish.cc", "/toolchain/cupidc_frontend_publish.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_statements.cc", "/toolchain/cupidc_frontend_statements.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_static_values.cc", "/toolchain/cupidc_frontend_static_values.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_syntax_nodes.cc", "/toolchain/cupidc_frontend_syntax_nodes.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_frontend_types.cc", "/toolchain/cupidc_frontend_types.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir.cc", "/toolchain/cupidc_ir.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_assembly.cc", "/toolchain/cupidc_ir_assembly.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_types.cc", "/toolchain/cupidc_ir_types.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_stack.cc", "/toolchain/cupidc_ir_stack.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_expressions.cc", "/toolchain/cupidc_ir_expressions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_arithmetic.cc", "/toolchain/cupidc_ir_arithmetic.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_stores.cc", "/toolchain/cupidc_ir_stores.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_initializers.cc", "/toolchain/cupidc_ir_initializers.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_control.cc", "/toolchain/cupidc_ir_control.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_ir_functions.cc", "/toolchain/cupidc_ir_functions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit.cc", "/toolchain/cupidc_emit.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_asm.cc", "/toolchain/cupidc_emit_asm.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_asm_registers.cc", "/toolchain/cupidc_emit_asm_registers.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_asm_x87.cc", "/toolchain/cupidc_emit_asm_x87.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_calls.cc", "/toolchain/cupidc_emit_calls.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_data.cc", "/toolchain/cupidc_emit_data.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_file_assembly.cc", "/toolchain/cupidc_emit_file_assembly.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_float.cc", "/toolchain/cupidc_emit_float.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_functions.cc", "/toolchain/cupidc_emit_functions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_instructions.cc", "/toolchain/cupidc_emit_instructions.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_types.cc", "/toolchain/cupidc_emit_types.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_wide.cc", "/toolchain/cupidc_emit_wide.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_emit_x86.cc", "/toolchain/cupidc_emit_x86.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidc_main.cc", "/toolchain/cupidc_main.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild.cc", "/toolchain/cupidbuild.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_host.cc", "/toolchain/cupidbuild_host.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidbuild_main.cc", "/toolchain/cupidbuild_main.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/hosted/i386-windows/runtime.cc", "/toolchain/hosted/i386-windows/runtime.o",
         HOST_TOOL_SOURCE_C, CTOOL_TRUE},
        {"/toolchain/tests/hosted_i386_windows_runtime_contract.cc",
         "/toolchain/tests/hosted_i386_windows_runtime_contract.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/seed_manifest.cc", "/toolchain/seed_manifest.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/seed_release.cc", "/toolchain/seed_release.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/contract_parse_internal.cc", "/toolchain/contract_parse_internal.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/path_encoding.cc", "/toolchain/path_encoding.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidbuild_artifacts.cc", "/toolchain/cupidbuild_artifacts.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/artifact_size_policy.cc", "/toolchain/artifact_size_policy.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/user_syscall_abi.cc", "/toolchain/user_syscall_abi.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidbuild_user_abi.cc", "/toolchain/cupidbuild_user_abi.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/iso_fixture_bundle.cc", "/toolchain/iso_fixture_bundle.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidbuild_iso.cc", "/toolchain/cupidbuild_iso.o", HOST_TOOL_SOURCE_C,
         CTOOL_FALSE},
        {"/toolchain/cupidbuild_iso_capture.cc", "/toolchain/cupidbuild_iso_capture.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_iso_image.cc", "/toolchain/cupidbuild_iso_image.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_iso_publication.cc", "/toolchain/cupidbuild_iso_publication.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/fat16_stage.cc", "/toolchain/fat16_stage.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/fat16_names.cc", "/toolchain/fat16_names.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/disk_image.cc", "/toolchain/disk_image.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_source_path.cc", "/toolchain/cupidbuild_source_path.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_source_file.cc", "/toolchain/cupidbuild_source_file.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_source_stage.cc", "/toolchain/cupidbuild_source_stage.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_disk_integer.cc", "/toolchain/cupidbuild_disk_integer.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_disk_options.cc", "/toolchain/cupidbuild_disk_options.o",
         HOST_TOOL_SOURCE_C, CTOOL_FALSE},
        {"/toolchain/cupidbuild_disk_input_discovery.cc",
         "/toolchain/cupidbuild_disk_input_discovery.o", HOST_TOOL_SOURCE_C, CTOOL_FALSE}};
    static const char *const cupidc_objects[] = {
        "start.o", "cupidc_main.o", "cupidc_emit.o", "cupidc_emit_asm.o",
        "cupidc_emit_asm_registers.o", "cupidc_emit_asm_x87.o", "cupidc_emit_calls.o",
        "cupidc_emit_data.o", "cupidc_emit_file_assembly.o", "cupidc_emit_float.o",
        "cupidc_emit_functions.o", "cupidc_emit_instructions.o", "cupidc_emit_types.o",
        "cupidc_emit_wide.o", "cupidc_emit_x86.o", "cupidc_ir.o", "cupidc_ir_assembly.o",
        "cupidc_ir_types.o", "cupidc_ir_stack.o", "cupidc_ir_expressions.o",
        "cupidc_ir_arithmetic.o", "cupidc_ir_stores.o", "cupidc_ir_initializers.o",
        "cupidc_ir_control.o", "cupidc_ir_functions.o", "cupidc_frontend.o",
        "cupidc_frontend_addresses.o", "cupidc_frontend_assembly_operands.o",
        "cupidc_frontend_assembly_validation.o", "cupidc_frontend_attributes.o",
        "cupidc_frontend_bindings.o", "cupidc_frontend_composite.o",
        "cupidc_frontend_constant_expression.o", "cupidc_frontend_conversions.o",
        "cupidc_frontend_declarations.o", "cupidc_frontend_declarators.o",
        "cupidc_frontend_definitions.o", "cupidc_frontend_floating_constants.o",
        "cupidc_frontend_initializers.o", "cupidc_frontend_layout_queries.o",
        "cupidc_frontend_literals.o", "cupidc_frontend_operators.o", "cupidc_frontend_postfix.o",
        "cupidc_frontend_publish.o", "cupidc_frontend_statements.o",
        "cupidc_frontend_static_values.o", "cupidc_frontend_syntax_nodes.o",
        "cupidc_frontend_types.o", "cupidc_type.o", "cupidc_pp.o", "cupidc_pp_lex.o",
        "cupidc_pp_expand.o", "cupidc_pp_condition.o", "cupidc_pp_directives.o", "ctool_host.o",
        "ctool.o", "elf32.o", "x86.o", "x86_decode.o", "x86_encode.o", "runtime.o"
    };
    static const char *const cupidasm_objects[] = {
        "start.o", "cupidasm_main.o", "cupidasm.o", "cupidasm_elf.o", "cupidasm_expr.o",
        "cupidasm_layout.o", "cupidasm_lex.o", "cupidasm_parse.o", "cupidasm_raw.o", "ctool_host.o",
        "ctool.o", "elf32.o", "x86.o", "x86_decode.o", "x86_encode.o", "runtime.o"
    };
    static const char *const cupiddis_objects[] = {
        "start.o", "cupiddis_main.o", "cupiddis.o", "cupiddis_order.o", "cupiddis_policy.o",
        "cupiddis_raw.o", "cupiddis_render_code.o", "cupiddis_render_metadata.o", "ctool_host.o",
        "ctool.o", "elf32.o", "x86.o", "x86_decode.o", "x86_encode.o", "runtime.o"
    };
    static const char *const cupidld_objects[] = {
        "start.o", "cupidld_main.o", "cupidld.o", "ctool_host.o", "ctool.o", "elf32.o", "runtime.o"
    };
    static const char *const cupidobj_objects[] = {
        "start.o", "cupidobj_main.o", "cupidobj.o", "iso_fixture_bundle.o", "ctool_host.o",
        "ctool.o", "elf32.o", "runtime.o"
    };
    static const char *const cupidbuild_objects[] = {
        "start.o", "cupidbuild_main.o", "cupidbuild.o", "cupidbuild_host.o", "ctool_host.o",
        "ctool.o", "elf32.o", "seed_manifest.o", "seed_release.o", "contract_parse_internal.o",
        "cupidbuild_artifacts.o", "artifact_size_policy.o", "user_syscall_abi.o",
        "cupidbuild_user_abi.o", "iso_fixture_bundle.o", "cupidbuild_iso.o",
        "cupidbuild_iso_capture.o", "cupidbuild_iso_image.o", "cupidbuild_iso_publication.o",
        "fat16_stage.o", "fat16_names.o", "disk_image.o", "cupidbuild_source_path.o",
        "cupidbuild_source_file.o", "cupidbuild_source_stage.o", "cupidbuild_disk_integer.o",
        "cupidbuild_disk_options.o", "cupidbuild_disk_input_discovery.o", "path_encoding.o",
        "runtime.o"
    };
    static const char *const runtime_objects[] = {
        "start.o", "hosted_i386_runtime_contract.o", "runtime.o"
    };
    const ctool_u32 source_count = (ctool_u32)(sizeof(source_cases) / sizeof(source_cases[0]));
    ctool_host_adapter_t adapter;
    ctool_limits_t limits = ctool_default_limits();
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *compiled_objects[sizeof(source_cases) / sizeof(source_cases[0])];
    ctool_buffer_t *repeat_objects[sizeof(source_cases) / sizeof(source_cases[0])];
    hosted_i386_profile_t profile;
    ctool_asm_request_t asm_request;
    ctool_asm_result_t asm_result;
    ctool_arena_mark_t source_mark;
    ctool_u32 index;
    ctool_status_t status;
    int failed = 1;
    (void)memset(compiled_objects, 0, sizeof(compiled_objects));
    (void)memset(repeat_objects, 0, sizeof(repeat_objects));
    limits.arena_bytes = 512u * 1024u * 1024u;
    status = ctool_host_adapter_init(&adapter, host_root);
    if (status != CTOOL_OK) {
        (void)fprintf(stderr, "Cupid tool host setup failed: %s\n", ctool_status_name(status));
        return 1;
    }
    config = ctool_host_job_config(&adapter, limits);
    status = ctool_job_open(&config, &job);
    if (status != CTOOL_OK) {
        (void)fprintf(stderr, "Cupid tool job setup failed: %s\n", ctool_status_name(status));
        return 1;
    }
    init_hosted_i386_profile(&profile);
    (void)memset(&asm_request, 0, sizeof(asm_request));
    asm_request.artifact = CTOOL_ASM_ARTIFACT_ELF32_REL;
    asm_request.initial_mode = CTOOL_X86_MODE_32;
    for (index = 0u; index < source_count; index++) {
        ctool_path_t path;
        ctool_source_t source;
        ctool_source_t object_source;
        ctool_elf32_object_t object;
        ctool_bytes_t compiled_bytes;
        ctool_bytes_t repeat_bytes;
        path.text = ctool_string(source_cases[index].source_path);
        source_mark = ctool_arena_mark(ctool_job_arena(job));
        (void)memset(&source, 0, sizeof(source));
        status = ctool_job_load_source(job, &path, &source);
        if (status == CTOOL_OK) {
            status =
                ctool_job_open_buffer(job, 1024u, limits.output_bytes, &compiled_objects[index]);
        }
        if (status == CTOOL_OK) {
            status = ctool_job_open_buffer(job, 1024u, limits.output_bytes, &repeat_objects[index]);
        }
        if (status == CTOOL_OK && source_cases[index].kind == HOST_TOOL_SOURCE_C) {
            status = emit_hosted_i386_source_with_extensions(job, &source, &profile,
                                                             source_cases[index].gnu_extensions,
                                                             compiled_objects[index]);
            if (status == CTOOL_OK) {
                status = emit_hosted_i386_source_with_extensions(job, &source, &profile,
                                                                 source_cases[index].gnu_extensions,
                                                                 repeat_objects[index]);
            }
        } else if (status == CTOOL_OK) {
            (void)memset(&asm_result, 0, sizeof(asm_result));
            status = ctool_asm_assemble(job, &source, &asm_request, compiled_objects[index],
                                        &asm_result);
            if (status == CTOOL_OK) {
                (void)memset(&asm_result, 0, sizeof(asm_result));
                status = ctool_asm_assemble(job, &source, &asm_request, repeat_objects[index],
                                            &asm_result);
            }
        }
        compiled_bytes = compiled_objects[index] == NULL
                             ? ctool_bytes(NULL, 0u)
                             : ctool_buffer_view(compiled_objects[index]);
        repeat_bytes = repeat_objects[index] == NULL ? ctool_bytes(NULL, 0u)
                                                     : ctool_buffer_view(repeat_objects[index]);
        if (status == CTOOL_OK &&
            (compiled_bytes.size == 0u || compiled_bytes.size != repeat_bytes.size ||
             memcmp(compiled_bytes.data, repeat_bytes.data, (size_t)compiled_bytes.size) != 0)) {
            (void)fprintf(stderr, "%s did not repeat the same object emission\n",
                          source_cases[index].source_path);
            status = CTOOL_ERR_INTERNAL;
        }
        object_source.path.text = ctool_string(source_cases[index].object_path);
        object_source.contents = compiled_bytes;
        (void)memset(&object, 0, sizeof(object));
        if (status == CTOOL_OK) {
            status = ctool_elf32_read(job, &object_source, &object);
        }
        if (status != CTOOL_OK || object.file_type != CTOOL_ELF32_ET_REL ||
            object.section_count <= 1u || object.symbol_count <= 1u ||
            object_source.contents.size == 0u) {
            (void)fprintf(stderr, "%s did not produce a linkable object: %s\n",
                          source_cases[index].source_path, ctool_status_name(status));
            goto cleanup;
        }
        status = ctool_arena_rewind(ctool_job_arena(job), source_mark);
        if (status != CTOOL_OK) {
            (void)fprintf(stderr, "%s could not release compiler scratch: %s\n",
                          source_cases[index].source_path, ctool_status_name(status));
            goto cleanup;
        }
    }
    if (link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupidasm_objects,
                       (ctool_u32)(sizeof(cupidasm_objects) / sizeof(cupidasm_objects[0])),
                       "/hosted/cupid-built-cupidasm", "ctool_asm_assemble",
                       cupidasm_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupiddis_objects,
                       (ctool_u32)(sizeof(cupiddis_objects) / sizeof(cupiddis_objects[0])),
                       "/hosted/cupid-built-cupiddis", "ctool_dis_inspect", cupiddis_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupidld_objects,
                       (ctool_u32)(sizeof(cupidld_objects) / sizeof(cupidld_objects[0])),
                       "/hosted/cupid-built-cupidld", "ctool_ld_link", cupidld_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupidobj_objects,
                       (ctool_u32)(sizeof(cupidobj_objects) / sizeof(cupidobj_objects[0])),
                       "/hosted/cupid-built-cupidobj", "ctool_obj_transform",
                       cupidobj_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupidc_objects,
                       (ctool_u32)(sizeof(cupidc_objects) / sizeof(cupidc_objects[0])),
                       "/hosted/cupid-built-cupidc", "ctool_c_emit_object", cupidc_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, cupidbuild_objects,
                       (ctool_u32)(sizeof(cupidbuild_objects) / sizeof(cupidbuild_objects[0])),
                       "/hosted/cupid-built-cupidbuild", "cupidbuild_assemble_object",
                       cupidbuild_output) == 0 ||
        link_host_tool(job, limits.output_bytes, source_cases, source_count, compiled_objects, runtime_objects,
                       (ctool_u32)(sizeof(runtime_objects) / sizeof(runtime_objects[0])),
                       "/hosted/cupid-built-runtime-contract", "runtime_contract_run",
                       runtime_output) == 0) {
        goto cleanup;
    }
    failed = 0;

cleanup:
    if (failed != 0) {
        (void)ctool_job_render_diagnostics(job);
    }
    for (index = 0u; index < source_count; index++) {
        if (compiled_objects[index] != NULL) {
            ctool_buffer_close(compiled_objects[index]);
        }
        if (repeat_objects[index] != NULL) {
            ctool_buffer_close(repeat_objects[index]);
        }
    }
    ctool_job_close(job);
    if (failed == 0) {
        (void)puts("self-host-link-tools: ok");
    }
    return failed;
}

int run_self_host_link_ctool_host(const char *host_root, const char *output_path) {
    static const char *const provided_imports[] = {
        "__errno_location", "stderr", "fopen", "fclose", "fseek", "ftell", "fread",
        "fwrite",           "malloc", "free"};
    static const char runtime_source_text[] =
        "typedef unsigned int size_t;\n"
        "typedef struct cupid_link_file FILE;\n"
        "FILE *stderr;\n"
        "FILE *fopen(const char *path, const char *mode) {\n"
        "  (void)path; (void)mode; return (FILE *)0;\n"
        "}\n"
        "int fclose(FILE *file) { (void)file; return 0; }\n"
        "int fseek(FILE *file, long offset, int origin) {\n"
        "  (void)file; (void)offset; (void)origin; return -1;\n"
        "}\n"
        "long ftell(FILE *file) { (void)file; return -1L; }\n"
        "size_t fread(void *target, size_t width, size_t count, FILE *file) {\n"
        "  (void)target; (void)width; (void)count; (void)file; return 0u;\n"
        "}\n"
        "size_t fwrite(const void *source, size_t width, size_t count,\n"
        "              FILE *file) {\n"
        "  (void)source; (void)width; (void)count; (void)file; return 0u;\n"
        "}\n"
        "void *malloc(size_t bytes) { (void)bytes; return (void *)0; }\n"
        "void free(void *allocation) { (void)allocation; }\n";
    static const char errno_source_text[] =
        "static int cupid_link_errno;\n"
        "int *__errno_location(void) { return &cupid_link_errno; }\n";
    static const char startup_source_text[] = "BITS 32\n"
                                              "extern ctool_host_adapter_init\n"
                                              "global _start\n"
                                              "section .text\n"
                                              "_start:\n"
                                              " and esp, 0xfffffff0\n"
                                              " sub esp, 8\n"
                                              " push root\n"
                                              " push adapter\n"
                                              " call ctool_host_adapter_init\n"
                                              " add esp, 16\n"
                                              " cmp eax, 0\n"
                                              " jne start_fail\n"
                                              " mov ecx, [adapter]\n"
                                              " push root\n"
                                              " pop edx\n"
                                              " cmp ecx, edx\n"
                                              " jne start_fail\n"
                                              " cmp dword [adapter + 4], 1\n"
                                              " jne start_fail\n"
                                              " xor ebx, ebx\n"
                                              " jmp start_exit\n"
                                              "start_fail:\n"
                                              " mov ebx, 1\n"
                                              "start_exit:\n"
                                              " mov eax, 1\n"
                                              " int 0x80\n"
                                              "section .data\n"
                                              "root: db 46, 0\n"
                                              "section .bss\n"
                                              "adapter: resd 2\n";
    ctool_host_adapter_t adapter;
    ctool_limits_t limits = ctool_default_limits();
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *host_object = NULL;
    ctool_buffer_t *runtime_object = NULL;
    ctool_buffer_t *errno_object = NULL;
    ctool_buffer_t *startup_object = NULL;
    ctool_buffer_t *first_image = NULL;
    ctool_buffer_t *repeat_image = NULL;
    ctool_buffer_t *failure_image = NULL;
    ctool_path_t host_path;
    ctool_source_t host_source;
    ctool_source_t runtime_source;
    ctool_source_t errno_source;
    ctool_source_t startup_source;
    ctool_source_t objects[4];
    ctool_source_t executable_source;
    hosted_i386_profile_t profile;
    ctool_asm_request_t asm_request;
    ctool_asm_result_t asm_result;
    ctool_ld_request_t link_request;
    ctool_ld_result_t first_result;
    ctool_ld_result_t repeat_result;
    ctool_ld_result_t failure_result;
    ctool_ld_result_t recovery_result;
    ctool_elf32_object_t executable;
    ctool_arena_mark_t link_mark;
    const ctool_diagnostic_t *diagnostic;
    const ctool_elf32_section_t *linked_text;
    const ctool_elf32_section_t *linked_rodata;
    const ctool_elf32_section_t *linked_data;
    const ctool_elf32_section_t *linked_bss;
    ctool_bytes_t first_bytes;
    ctool_bytes_t repeat_bytes;
    ctool_status_t status;
    int failed = 1;
    limits.arena_bytes = 256u * 1024u * 1024u;
    status = ctool_host_adapter_init(&adapter, host_root);
    if (status != CTOOL_OK) {
        return 1;
    }
    config = ctool_host_job_config(&adapter, limits);
    status = ctool_job_open(&config, &job);
    if (status != CTOOL_OK) {
        return 1;
    }
    status = ctool_job_open_buffer(job, 1024u, limits.output_bytes, &host_object);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, limits.output_bytes, &runtime_object);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, limits.output_bytes, &errno_object);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 256u, limits.output_bytes, &startup_object);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, limits.output_bytes, &first_image);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, limits.output_bytes, &repeat_image);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 4096u, limits.output_bytes, &failure_image);
    }
    if (status != CTOOL_OK) {
        goto cleanup;
    }

    host_path.text = ctool_string("/toolchain/ctool_host.cc");
    (void)memset(&host_source, 0, sizeof(host_source));
    status = ctool_job_load_source(job, &host_path, &host_source);
    init_hosted_i386_profile(&profile);
    if (status == CTOOL_OK) {
        status = emit_hosted_i386_source(job, &host_source, &profile, host_object);
    }
    runtime_source.path.text = ctool_string("/hosted/link-runtime.c");
    runtime_source.contents =
        ctool_bytes(runtime_source_text, (ctool_u32)(sizeof(runtime_source_text) - 1u));
    if (status == CTOOL_OK) {
        status = emit_hosted_i386_source(job, &runtime_source, &profile, runtime_object);
    }
    errno_source.path.text = ctool_string("/hosted/link-errno.c");
    errno_source.contents =
        ctool_bytes(errno_source_text, (ctool_u32)(sizeof(errno_source_text) - 1u));
    if (status == CTOOL_OK) {
        status = emit_hosted_i386_source(job, &errno_source, &profile, errno_object);
    }
    startup_source.path.text = ctool_string("/hosted/link-start.asm");
    startup_source.contents =
        ctool_bytes(startup_source_text, (ctool_u32)(sizeof(startup_source_text) - 1u));
    (void)memset(&asm_request, 0, sizeof(asm_request));
    asm_request.artifact = CTOOL_ASM_ARTIFACT_ELF32_REL;
    asm_request.initial_mode = CTOOL_X86_MODE_32;
    (void)memset(&asm_result, 0, sizeof(asm_result));
    if (status == CTOOL_OK) {
        status =
            ctool_asm_assemble(job, &startup_source, &asm_request, startup_object, &asm_result);
    }
    if (status != CTOOL_OK) {
        (void)fprintf(stderr, "host adapter input objects failed: %s\n", ctool_status_name(status));
        goto cleanup;
    }

    (void)memset(objects, 0, sizeof(objects));
    objects[0].path.text = ctool_string("/hosted/link-start.o");
    objects[0].contents = ctool_buffer_view(startup_object);
    objects[1].path.text = ctool_string("/toolchain/ctool_host.o");
    objects[1].contents = ctool_buffer_view(host_object);
    objects[2].path.text = ctool_string("/hosted/link-runtime.o");
    objects[2].contents = ctool_buffer_view(runtime_object);
    objects[3].path.text = ctool_string("/hosted/link-errno.o");
    objects[3].contents = ctool_buffer_view(errno_object);
    (void)memset(&link_request, 0, sizeof(link_request));
    link_request.objects = objects;
    link_request.object_count = 4u;
    link_request.image_kind = CTOOL_LD_IMAGE_ELF32;
    link_request.layout.kind = CTOOL_LD_LAYOUT_FIXED_TEXT;
    link_request.layout.as.fixed_text.base_address = 0x08048000u;
    link_request.layout.as.fixed_text.entry_symbol = ctool_string("_start");
    link_request.maximum_image_span = 1024u * 1024u;
    link_mark = ctool_arena_mark(ctool_job_arena(job));
    (void)memset(&first_result, 0xa5, sizeof(first_result));
    status = ctool_ld_link(job, &link_request, first_image, &first_result);
    (void)memset(&repeat_result, 0xa5, sizeof(repeat_result));
    if (status == CTOOL_OK) {
        status = ctool_ld_link(job, &link_request, repeat_image, &repeat_result);
    }
    first_bytes = ctool_buffer_view(first_image);
    repeat_bytes = ctool_buffer_view(repeat_image);
    if (status != CTOOL_OK ||
        obj_test_arena_marks_equal(link_mark, ctool_arena_mark(ctool_job_arena(job))) == 0 ||
        first_bytes.size == 0u || first_bytes.size != repeat_bytes.size ||
        memcmp(first_bytes.data, repeat_bytes.data, (size_t)first_bytes.size) != 0 ||
        memcmp(&first_result, &repeat_result, sizeof(first_result)) != 0) {
        (void)fprintf(stderr, "host adapter deterministic link failed: %s\n",
                      ctool_status_name(status));
        goto cleanup;
    }

    link_request.object_count = 3u;
    (void)memset(&failure_result, 0xa5, sizeof(failure_result));
    status = ctool_ld_link(job, &link_request, failure_image, &failure_result);
    diagnostic = ctool_job_diagnostic(job, 0u);
    if (status != CTOOL_ERR_INPUT || ctool_buffer_view(failure_image).size != 0u ||
        failure_result.bytes != 0u || failure_result.entry != 0u ||
        failure_result.load_address != 0u || failure_result.loaded_end != 0u ||
        failure_result.memory_end != 0u || failure_result.output_section_count != 0u ||
        failure_result.resolved_symbol_count != 0u ||
        failure_result.applied_relocation_count != 0u ||
        failure_result.imported_symbol_count != 0u || failure_result.imported_library_count != 0u ||
        ctool_job_diagnostic_count(job) != 1u || diagnostic == NULL ||
        diagnostic->code != CTOOL_LD_DIAG_UNDEFINED_SYMBOL ||
        obj_test_string_equal(diagnostic->path, "/toolchain/ctool_host.o") == 0 ||
        obj_test_arena_marks_equal(link_mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "host adapter unresolved import check differs\n");
        goto cleanup;
    }
    link_request.object_count = 4u;
    (void)memset(&recovery_result, 0xa5, sizeof(recovery_result));
    status = ctool_ld_link(job, &link_request, failure_image, &recovery_result);
    if (status != CTOOL_OK || ctool_buffer_view(failure_image).size != first_bytes.size ||
        memcmp(ctool_buffer_view(failure_image).data, first_bytes.data, (size_t)first_bytes.size) !=
            0 ||
        memcmp(&recovery_result, &first_result, sizeof(first_result)) != 0 ||
        ctool_job_diagnostic_count(job) != 1u ||
        obj_test_arena_marks_equal(link_mark, ctool_arena_mark(ctool_job_arena(job))) == 0) {
        (void)fprintf(stderr, "host adapter same-job link recovery differs\n");
        goto cleanup;
    }

    executable_source.path.text = ctool_string("/hosted/ctool-host-smoke");
    executable_source.contents = first_bytes;
    (void)memset(&executable, 0, sizeof(executable));
    status = ctool_elf32_read(job, &executable_source, &executable);
    linked_text = status == CTOOL_OK ? obj_test_find_section(&executable, ".text") : NULL;
    linked_rodata = status == CTOOL_OK ? obj_test_find_section(&executable, ".rodata") : NULL;
    linked_data = status == CTOOL_OK ? obj_test_find_section(&executable, ".data") : NULL;
    linked_bss = status == CTOOL_OK ? obj_test_find_section(&executable, ".bss") : NULL;
    if (status != CTOOL_OK || executable.file_type != CTOOL_ELF32_ET_EXEC ||
        executable.entry_point != first_result.entry || first_result.entry != 0x08048000u ||
        first_result.load_address != 0x08048000u || first_result.loaded_end != 0x0804b002u ||
        first_result.memory_end != 0x0804c010u || first_result.bytes != 21592u ||
        first_bytes.size != 21592u || first_result.output_section_count != 4u ||
        first_result.resolved_symbol_count != 24u || first_result.applied_relocation_count != 45u ||
        first_result.imported_symbol_count != 0u || first_result.imported_library_count != 0u ||
        executable.program_header_count != 5u || executable.section_count != 8u ||
        executable.symbol_count != 25u || executable.relocation_count != 0u ||
        linked_text == NULL || linked_text->contents.size != 5225u || linked_rodata == NULL ||
        linked_rodata->contents.size != 9u || linked_data == NULL ||
        linked_data->contents.size != 2u || linked_bss == NULL || linked_bss->size != 16u ||
        linked_image_has_no_undefined_symbols(&executable) == 0 ||
        linked_image_defines_symbols(
            &executable, provided_imports,
            (ctool_u32)(sizeof(provided_imports) / sizeof(provided_imports[0]))) == 0 ||
        obj_test_find_symbol(&executable, "_start") == NULL ||
        obj_test_find_symbol(&executable, "ctool_host_adapter_init") == NULL ||
        obj_test_find_symbol(&executable, "__errno_location") == NULL ||
        write_native_bytes(output_path, first_bytes) == 0) {
        (void)fprintf(stderr,
                      "host adapter linked image differs: %s bytes=%u entry=%x "
                      "sections=%u relocations=%u\n",
                      ctool_status_name(status), first_result.bytes, first_result.entry,
                      first_result.output_section_count, first_result.applied_relocation_count);
        goto cleanup;
    }
    failed = 0;

cleanup:
    if (failed != 0 && job != NULL) {
        (void)ctool_job_render_diagnostics(job);
    }
    if (failure_image != NULL) {
        ctool_buffer_close(failure_image);
    }
    if (repeat_image != NULL) {
        ctool_buffer_close(repeat_image);
    }
    if (first_image != NULL) {
        ctool_buffer_close(first_image);
    }
    if (startup_object != NULL) {
        ctool_buffer_close(startup_object);
    }
    if (errno_object != NULL) {
        ctool_buffer_close(errno_object);
    }
    if (runtime_object != NULL) {
        ctool_buffer_close(runtime_object);
    }
    if (host_object != NULL) {
        ctool_buffer_close(host_object);
    }
    if (job != NULL) {
        ctool_job_close(job);
    }
    if (failed == 0) {
        (void)puts("self-host-link-ctool-host: ok");
    }
    return failed;
}

static int validate_self_host_frontier_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_u32 callback_null[] = {0u};
    const ctool_u32 callback_present[] = {1u};
    const ctool_u32 pointer_bits[] = {0x89abcdefu};
    const ctool_u32 wide_bits[] = {0x89abcdefu, 0x81234567u};
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size != 859u || structure_text_fingerprint(text->contents) != 0x125764f0u ||
        object->symbol_count != 11u || object->relocation_count != 2u) {
        (void)fprintf(stderr,
                      "self-host frontier object inventory differs: text=%u "
                      "fingerprint=%08x symbols=%u relocations=%u\n",
                      text == NULL ? 0u : text->contents.size,
                      text == NULL ? 0u : structure_text_fingerprint(text->contents),
                      object == NULL ? 0u : object->symbol_count,
                      object == NULL ? 0u : object->relocation_count);
        return 0;
    }
    return expect_wide_oracle_low_result(job, object, text, "nested_lane", NULL, 0u, 0x55667788u,
                                         "nested union structure copy") &&
                   expect_wide_oracle_low_result(job, object, text, "snapshot_member", NULL, 0u,
                                                 0x12345678u, "structure snapshot member read") &&
                   expect_wide_oracle_low_result(job, object, text, "callback_present",
                                                 callback_null, 1u, 0u,
                                                 "null function pointer comparison") &&
                   expect_wide_oracle_low_result(job, object, text, "callback_present",
                                                 callback_present, 1u, 1u,
                                                 "non-null function pointer comparison") &&
                   expect_wide_oracle_result(job, object, text, "pointer_bits", pointer_bits, 1u,
                                             0x89abcdefu, 0u, "object pointer widening") &&
                   expect_wide_oracle_result(job, object, text, "signed_pointer_bits", pointer_bits,
                                             1u, 0x89abcdefu, 0u,
                                             "signed object pointer widening") &&
                   expect_wide_oracle_low_result(job, object, text, "bits_pointer", wide_bits, 2u,
                                                 0x89abcdefu, "wide integer pointer narrowing") &&
                   expect_wide_oracle_low_result(job, object, text, "signed_bits_pointer",
                                                 wide_bits, 2u, 0x89abcdefu,
                                                 "signed wide integer pointer narrowing")
               ? 1
               : 0;
}

int run_self_host_frontier_object(const char *host_root) {
    static const char source[] =
        "typedef unsigned long long uptr_t;\n"
        "typedef signed long long sptr_t;\n"
        "typedef int (*callback_t)(int);\n"
        "struct nested { union { uptr_t wide; int lane[2]; } detail; int tail; };\n"
        "struct pair { int first; uptr_t second; };\n"
        "struct nested copy_nested(struct nested value) {\n"
        "  struct nested copy = value; copy = value; return copy;\n"
        "}\n"
        "struct pair return_pair(struct pair value) { return value; }\n"
        "int callback_present(callback_t callback) {\n"
        "  return callback != (int (*)(int))0;\n"
        "}\n"
        "int returned_member(struct pair value) { return return_pair(value).first; }\n"
        "uptr_t pointer_bits(void *pointer) { return (uptr_t)pointer; }\n"
        "void *bits_pointer(uptr_t bits) { return (void *)bits; }\n"
        "sptr_t signed_pointer_bits(void *pointer) { return (sptr_t)pointer; }\n"
        "void *signed_bits_pointer(sptr_t bits) { return (void *)bits; }\n"
        "int nested_lane(void) {\n"
        "  struct nested value; struct nested copy;\n"
        "  value.detail.wide = 0x1122334455667788ULL; value.tail = 7;\n"
        "  copy = value; return copy.detail.lane[0];\n"
        "}\n"
        "int snapshot_member(void) {\n"
        "  struct pair value; value.first = 0x12345678; value.second = 9;\n"
        "  return returned_member(value);\n"
        "}\n";
    static const char function_pointer_wide[] =
        "typedef unsigned long long uptr_t;\n"
        "typedef int (*callback_t)(int);\n"
        "uptr_t bad(callback_t callback) { return (uptr_t)callback; }\n";
    static const char wide_function_pointer[] =
        "typedef unsigned long long uptr_t;\n"
        "typedef int (*callback_t)(int);\n"
        "callback_t bad(uptr_t bits) { return (callback_t)bits; }\n";
    static const char top_union[] = "union value { int integer; unsigned long long wide; };\n"
                                    "union value copy(union value input) { return input; }\n";
    static const char aggregate_rvalue_member[] =
        "struct leaf { int value; };\n"
        "struct branch { struct leaf child; };\n"
        "struct branch return_branch(struct branch value) { return value; }\n"
        "struct leaf bad(struct branch value) {\n"
        "  return return_branch(value).child;\n"
        "}\n";
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_buffer_t *first = NULL;
    ctool_buffer_t *second = NULL;
    ctool_buffer_t *failure = NULL;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t negative;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&negative, 0, sizeof(negative));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source(job, "/self-host-frontier-object.c", source, &unit)) {
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "self-host frontier object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "self-host frontier object")) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    object_source.path.text = ctool_string("/self-host-frontier-object.o");
    object_source.contents = first_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read self-host frontier object") ||
        !validate_self_host_frontier_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_parse_source(job, "/function-pointer-wide-object.c", function_pointer_wide,
                               &negative) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &negative, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
            "CupidC IR lowering does not yet support this conversion",
            "function pointer wide object cast") ||
        !obj_test_parse_source(job, "/wide-function-pointer-object.c", wide_function_pointer,
                               &negative) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &negative, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_CONVERSION,
            "CupidC IR lowering does not yet support this conversion",
            "wide function pointer object cast") ||
        !obj_test_parse_source(job, "/aggregate-rvalue-member-object.c", aggregate_rvalue_member,
                               &negative) ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &negative, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "aggregate member from structure rvalue object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered self-host frontier object")) {
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "self-host frontier object is not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_parse_source(job, "/top-union-object.c", top_union, &negative) ||
        !obj_test_expect_object_success_preserves_unit(job, &negative, failure,
                                                       "top-level union object value")) {
        goto cleanup;
    }
    if (!validate_active_self_host_frontier_objects(host_root, 0u, 13u)) {
        (void)fprintf(stderr, "active self-host frontier object validation failed\n");
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (failure != NULL) {
        ctool_buffer_close(failure);
    }
    if (second != NULL) {
        ctool_buffer_close(second);
    }
    if (first != NULL) {
        ctool_buffer_close(first);
    }
    if (job != NULL) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("self-host-frontier: ok");
        return 0;
    }
    return 1;
}

int run_self_host_frontier_cupidobj_object(const char *host_root) {
    if (!validate_active_self_host_frontier_objects(host_root, 3u, 4u)) {
        return 1;
    }
    (void)puts("self-host-frontier-cupidobj: ok");
    return 0;
}
