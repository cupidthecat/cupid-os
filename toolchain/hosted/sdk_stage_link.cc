/**
 * @file sdk_stage_link.cc
 * @brief Run hosted SDK compilation and linking stages.
 *
 * The worker selects compile and link requests and coordinates stage
 * execution.
 */
#include "contract_parse_internal.h"
#include "cupidbuild.h"
#include "cupidbuild_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDK_PATH_BYTES 8192u
#define SDK_IMAGE_BYTES 67108864u
#define SDK_LINK_TIMEOUT 360000u
#define SDK_LINK_DEPENDENCIES 105u
#define SDK_AUTHOR_PAIRS 192u
#define SDK_AUTHOR_NAME_BYTES 64u
#define SDK_AUTHOR_PATH_BYTES 128u
#define SDK_AUTHOR_PLAN_BYTES 1048576u
#define SDK_AUTHOR_REQUEST_BYTES 268435456u
#define SDK_AUTHOR_REPORT_BYTES 1048576u
#define SDK_AUTHOR_OBSERVATIONS 256u
#define SDK_AUTHOR_OBSERVATION_LANES 3u
#define SDK_AUTHOR_OBSERVATION_LIMIT (SDK_AUTHOR_OBSERVATIONS * SDK_AUTHOR_OBSERVATION_LANES + SEED_ARTIFACT_COUNT)
#define SDK_AUTHOR_FILE_LIMIT (SDK_AUTHOR_OBSERVATION_LIMIT + SDK_AUTHOR_PAIRS * 2u)
#define SDK_BUNDLE_INPUTS 512u
#define SDK_BUNDLE_PATH_BYTES 4094u
#define SDK_BUNDLE_HEADER_BYTES 12u
/* Request rows hold a length-prefixed path, a size, and a length-prefixed SHA-256. */
#define SDK_BUNDLE_REQUEST_BYTES \
    (SDK_BUNDLE_HEADER_BYTES + SDK_BUNDLE_INPUTS * (SDK_BUNDLE_PATH_BYTES + 44u))

/* Tool indexes use the checked seed artifact order. */
enum {
    SDK_STAGE_OBJECT = -1,
    SDK_STAGE_ASSEMBLER = 0,
    SDK_STAGE_COMPILER = 1,
    SDK_STAGE_LINKER = 3,
    SDK_STAGE_BUILD = 5,
};

typedef struct {
    const char *role;
    const char *image;
    /* Ordered objects between the contract object and the Linux runtime. */
    const char *dependencies[SDK_LINK_DEPENDENCIES + 1u];
} sdk_contract_link_t;

static const sdk_contract_link_t sdk_contract_links[] = {
    {"core", "core-contract.elf", {"ctool_host.o", "ctool.o"}},
    {"user-syscall-abi", "user-syscall-abi-contract.elf",
     {"user_syscall_abi.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-pp", "cupidc-pp-contract.elf", {"cupidc_pp.o", "cupidc_pp_lex.o", "cupidc_pp_expand.o", "cupidc_pp_condition.o", "cupidc_pp_directives.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-type", "cupidc-type-contract.elf", {"cupidc_type.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-frontend", "cupidc-frontend-contract.elf",
     {"cupidc_frontend.o", "cupidc_frontend_addresses.o", "cupidc_frontend_assembly_operands.o", "cupidc_frontend_assembly_validation.o", "cupidc_frontend_attributes.o", "cupidc_frontend_bindings.o", "cupidc_frontend_composite.o", "cupidc_frontend_constant_expression.o", "cupidc_frontend_conversions.o", "cupidc_frontend_declarations.o", "cupidc_frontend_declarators.o", "cupidc_frontend_definitions.o", "cupidc_frontend_floating_constants.o", "cupidc_frontend_initializers.o", "cupidc_frontend_layout_queries.o", "cupidc_frontend_literals.o", "cupidc_frontend_operators.o", "cupidc_frontend_postfix.o", "cupidc_frontend_publish.o", "cupidc_frontend_statements.o", "cupidc_frontend_static_values.o", "cupidc_frontend_syntax_nodes.o", "cupidc_frontend_types.o", "cupidc_type.o", "cupidc_pp.o", "cupidc_pp_lex.o", "cupidc_pp_expand.o", "cupidc_pp_condition.o", "cupidc_pp_directives.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-ir", "cupidc-ir-contract.elf",
     {"cupidc_ir.o", "cupidc_ir_assembly.o", "cupidc_ir_types.o", "cupidc_ir_stack.o", "cupidc_ir_expressions.o", "cupidc_ir_arithmetic.o", "cupidc_ir_stores.o", "cupidc_ir_initializers.o", "cupidc_ir_control.o", "cupidc_ir_functions.o", "cupidc_frontend.o", "cupidc_frontend_addresses.o", "cupidc_frontend_assembly_operands.o", "cupidc_frontend_assembly_validation.o", "cupidc_frontend_attributes.o", "cupidc_frontend_bindings.o", "cupidc_frontend_composite.o", "cupidc_frontend_constant_expression.o", "cupidc_frontend_conversions.o", "cupidc_frontend_declarations.o", "cupidc_frontend_declarators.o", "cupidc_frontend_definitions.o", "cupidc_frontend_floating_constants.o", "cupidc_frontend_initializers.o", "cupidc_frontend_layout_queries.o", "cupidc_frontend_literals.o", "cupidc_frontend_operators.o", "cupidc_frontend_postfix.o", "cupidc_frontend_publish.o", "cupidc_frontend_statements.o", "cupidc_frontend_static_values.o", "cupidc_frontend_syntax_nodes.o", "cupidc_frontend_types.o", "cupidc_type.o", "cupidc_pp.o", "cupidc_pp_lex.o", "cupidc_pp_expand.o", "cupidc_pp_condition.o", "cupidc_pp_directives.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-object", "cupidc-object-contract.elf",
     {"cupidc-object-aggregates-contract.o",
      "cupidc-object-attributes-contract.o",
      "cupidc-object-automatic-contract.o",
      "cupidc-object-bit-fields-contract.o",
      "cupidc-object-bridges-contract.o",
      "cupidc-object-control-contract.o",
      "cupidc-object-conversions-contract.o",
      "cupidc-object-declarations-contract.o",
      "cupidc-object-descriptors-contract.o",
      "cupidc-object-entry-contract.o",
      "cupidc-object-execution-contract.o",
      "cupidc-object-extended-contract.o",
      "cupidc-object-file-fabs-contract.o",
      "cupidc-object-file-math-contract.o",
      "cupidc-object-floating-math-contract.o",
      "cupidc-object-hosted-contract.o",
      "cupidc-object-inline-asm-contract.o",
      "cupidc-object-integer-contract.o",
      "cupidc-object-literals-contract.o",
      "cupidc-object-narrow-contract.o",
      "cupidc-object-pointers-contract.o",
      "cupidc-object-ports-contract.o",
      "cupidc-object-powers-contract.o",
      "cupidc-object-returns-contract.o",
      "cupidc-object-scalars-contract.o",
      "cupidc-object-simd-contract.o",
      "cupidc-object-static-checks-contract.o",
      "cupidc-object-static-data-contract.o",
      "cupidc-object-support-contract.o",
      "cupidc-object-transcendentals-contract.o",
      "cupidc-object-transport-contract.o",
      "cupidc-object-wide-calls-contract.o",
      "cupidc-object-wide-ops-contract.o",
      "cupidc-object-wide-values-contract.o",
      "cupidc_emit.o", "cupidc_emit_asm.o", "cupidc_emit_asm_registers.o", "cupidc_emit_asm_x87.o", "cupidc_emit_calls.o", "cupidc_emit_data.o", "cupidc_emit_file_assembly.o", "cupidc_emit_float.o", "cupidc_emit_functions.o", "cupidc_emit_instructions.o", "cupidc_emit_types.o", "cupidc_emit_wide.o", "cupidc_emit_x86.o", "cupidc_ir.o", "cupidc_ir_assembly.o", "cupidc_ir_types.o", "cupidc_ir_stack.o", "cupidc_ir_expressions.o", "cupidc_ir_arithmetic.o", "cupidc_ir_stores.o", "cupidc_ir_initializers.o", "cupidc_ir_control.o", "cupidc_ir_functions.o", "cupidc_frontend.o", "cupidc_frontend_addresses.o", "cupidc_frontend_assembly_operands.o", "cupidc_frontend_assembly_validation.o", "cupidc_frontend_attributes.o", "cupidc_frontend_bindings.o", "cupidc_frontend_composite.o", "cupidc_frontend_constant_expression.o", "cupidc_frontend_conversions.o", "cupidc_frontend_declarations.o", "cupidc_frontend_declarators.o", "cupidc_frontend_definitions.o", "cupidc_frontend_floating_constants.o", "cupidc_frontend_initializers.o", "cupidc_frontend_layout_queries.o", "cupidc_frontend_literals.o", "cupidc_frontend_operators.o", "cupidc_frontend_postfix.o", "cupidc_frontend_publish.o", "cupidc_frontend_statements.o", "cupidc_frontend_static_values.o", "cupidc_frontend_syntax_nodes.o", "cupidc_frontend_types.o", "cupidc_type.o", "cupidc_pp.o", "cupidc_pp_lex.o", "cupidc_pp_expand.o", "cupidc_pp_condition.o", "cupidc_pp_directives.o",
      "cupidasm.o", "cupidasm_elf.o", "cupidasm_expr.o", "cupidasm_layout.o", "cupidasm_lex.o", "cupidasm_parse.o", "cupidasm_raw.o", "cupidld.o", "x86.o", "x86_decode.o", "x86_encode.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"elf32", "elf32-contract.elf", {"elf32.o", "ctool_host.o", "ctool.o"}},
    {"x86", "x86-contract.elf", {"x86.o", "x86_decode.o", "x86_encode.o", "ctool_host.o", "ctool.o"}},
    {"cupiddis", "cupiddis-contract.elf",
     {"cupiddis-images-contract.o", "cupiddis-raw-contract.o",
      "cupiddis.o", "cupiddis_order.o", "cupiddis_policy.o", "cupiddis_raw.o", "cupiddis_render_code.o", "cupiddis_render_metadata.o", "x86.o", "x86_decode.o", "x86_encode.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm", "cupidasm-contract.elf", {"cupidasm.o", "cupidasm_elf.o", "cupidasm_expr.o", "cupidasm_layout.o", "cupidasm_lex.o", "cupidasm_parse.o", "cupidasm_raw.o", "x86.o", "x86_decode.o", "x86_encode.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm-demos", "cupidasm-demos-contract.elf",
     {"cupidasm.o", "cupidasm_elf.o", "cupidasm_expr.o", "cupidasm_layout.o", "cupidasm_lex.o", "cupidasm_parse.o", "cupidasm_raw.o", "x86.o", "x86_decode.o", "x86_encode.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm-kernel-elf", "cupidasm-kernel-elf-contract.elf",
     {"as_elf.o", "cupidld.o", "cupidasm.o", "cupidasm_elf.o", "cupidasm_expr.o", "cupidasm_layout.o", "cupidasm_lex.o", "cupidasm_parse.o", "cupidasm_raw.o", "x86.o", "x86_decode.o", "x86_encode.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidobj", "cupidobj-contract.elf", {"cupidobj.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidld", "cupidld-contract.elf", {"cupidld.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"runtime", "cupidc-runtime-contract.elf", {NULL}},
};

typedef struct {
    const char *role;
    const char *source;
    const char *extra_include;
    unsigned int timeout;
    unsigned int profile;
} sdk_contract_compile_t;

enum {
    SDK_COMPILE_GNU = 1u,
    SDK_COMPILE_WIN32 = 2u,
    SDK_COMPILE_WINDOWS_UTF8_RUNTIME = 4u,
    SDK_COMPILE_WINDOWS_UTF8_BUILD = 8u,
};

static const sdk_contract_compile_t sdk_contract_compiles[] = {
    {"as_elf", "/kernel/lang/as_elf.cc", "/kernel/lang", 360000u, 0},
    {"core", "/toolchain/tests/core_contract.cc", NULL, 900000u, 0},
    {"user-syscall-abi", "/toolchain/tests/user_syscall_abi_contract.cc", NULL, 900000u, 0},
    {"cupidc-pp", "/toolchain/tests/cupidc_pp_contract.cc", NULL, 900000u, 0},
    {"cupidc-type", "/toolchain/tests/cupidc_type_contract.cc", NULL, 900000u, 0},
    {"cupidc-frontend", "/toolchain/tests/cupidc_frontend_contract.cc", NULL, 900000u, 0},
    {"cupidc-ir", "/toolchain/tests/cupidc_ir_contract.cc", NULL, 900000u, 0},
    {"cupidc-object", "/toolchain/tests/cupidc_object_contract.cc", NULL, 1800000u, 0},
    {"elf32", "/toolchain/tests/elf32_contract.cc", NULL, 900000u, 0},
    {"x86", "/toolchain/tests/x86_contract.cc", "/toolchain/tests", 900000u, 0},
    {"cupiddis", "/toolchain/tests/cupiddis_contract.cc", NULL, 900000u, 0},
    {"cupidasm", "/toolchain/tests/cupidasm_contract.cc", NULL, 900000u, 0},
    {"cupidasm-demos", "/toolchain/tests/cupidasm_demos_contract.cc", NULL, 900000u, 0},
    {"cupidasm-kernel-elf", "/toolchain/tests/cupidasm_kernel_elf_contract.cc", "/kernel/lang", 900000u, 0},
    {"cupidobj", "/toolchain/tests/cupidobj_contract.cc", NULL, 900000u, 0},
    {"cupidld", "/toolchain/tests/cupidld_contract.cc", NULL, 900000u, 0},
    {"cupiddis-images", "/toolchain/tests/cupiddis/images_contract.cc", NULL, 900000u, 0},
    {"cupiddis-raw", "/toolchain/tests/cupiddis/raw_contract.cc", NULL, 900000u, 0},
    {"cupidc-object-aggregates", "/toolchain/tests/cupidc_object/aggregates.cc", NULL, 900000u, 0},
    {"cupidc-object-attributes", "/toolchain/tests/cupidc_object/attributes.cc", NULL, 900000u, 0},
    {"cupidc-object-automatic", "/toolchain/tests/cupidc_object/automatic.cc", NULL, 900000u, 0},
    {"cupidc-object-bit-fields", "/toolchain/tests/cupidc_object/bit_fields.cc", NULL, 900000u, 0},
    {"cupidc-object-bridges", "/toolchain/tests/cupidc_object/bridges.cc", NULL, 900000u, 0},
    {"cupidc-object-control", "/toolchain/tests/cupidc_object/control.cc", NULL, 900000u, 0},
    {"cupidc-object-conversions", "/toolchain/tests/cupidc_object/conversions.cc", NULL, 900000u, 0},
    {"cupidc-object-declarations", "/toolchain/tests/cupidc_object/declarations.cc", NULL, 900000u, 0},
    {"cupidc-object-descriptors", "/toolchain/tests/cupidc_object/descriptors.cc", NULL, 900000u, 0},
    {"cupidc-object-entry", "/toolchain/tests/cupidc_object/entry.cc", NULL, 900000u, 0},
    {"cupidc-object-execution", "/toolchain/tests/cupidc_object/execution.cc", NULL, 900000u, 0},
    {"cupidc-object-extended", "/toolchain/tests/cupidc_object/extended.cc", NULL, 900000u, 0},
    {"cupidc-object-file-fabs", "/toolchain/tests/cupidc_object/file_fabs.cc", NULL, 900000u, 0},
    {"cupidc-object-file-math", "/toolchain/tests/cupidc_object/file_math.cc", NULL, 900000u, 0},
    {"cupidc-object-floating-math", "/toolchain/tests/cupidc_object/floating_math.cc", NULL, 900000u, 0},
    {"cupidc-object-hosted", "/toolchain/tests/cupidc_object/hosted.cc", NULL, 900000u, 0},
    {"cupidc-object-inline-asm", "/toolchain/tests/cupidc_object/inline_asm.cc", NULL, 900000u, 0},
    {"cupidc-object-integer", "/toolchain/tests/cupidc_object/integer.cc", NULL, 900000u, 0},
    {"cupidc-object-literals", "/toolchain/tests/cupidc_object/literals.cc", NULL, 900000u, 0},
    {"cupidc-object-narrow", "/toolchain/tests/cupidc_object/narrow.cc", NULL, 900000u, 0},
    {"cupidc-object-pointers", "/toolchain/tests/cupidc_object/pointers.cc", NULL, 900000u, 0},
    {"cupidc-object-ports", "/toolchain/tests/cupidc_object/ports.cc", NULL, 900000u, 0},
    {"cupidc-object-powers", "/toolchain/tests/cupidc_object/powers.cc", NULL, 900000u, 0},
    {"cupidc-object-returns", "/toolchain/tests/cupidc_object/returns.cc", NULL, 900000u, 0},
    {"cupidc-object-scalars", "/toolchain/tests/cupidc_object/scalars.cc", NULL, 900000u, 0},
    {"cupidc-object-simd", "/toolchain/tests/cupidc_object/simd.cc", NULL, 900000u, 0},
    {"cupidc-object-static-checks", "/toolchain/tests/cupidc_object/static_checks.cc", NULL, 900000u, 0},
    {"cupidc-object-static-data", "/toolchain/tests/cupidc_object/static_data.cc", NULL, 900000u, 0},
    {"cupidc-object-support", "/toolchain/tests/cupidc_object/support.cc", NULL, 900000u, 0},
    {"cupidc-object-transcendentals", "/toolchain/tests/cupidc_object/transcendentals.cc", NULL, 900000u, 0},
    {"cupidc-object-transport", "/toolchain/tests/cupidc_object/transport.cc", NULL, 900000u, 0},
    {"cupidc-object-wide-calls", "/toolchain/tests/cupidc_object/wide_calls.cc", NULL, 900000u, 0},
    {"cupidc-object-wide-ops", "/toolchain/tests/cupidc_object/wide_ops.cc", NULL, 900000u, 0},
    {"cupidc-object-wide-values", "/toolchain/tests/cupidc_object/wide_values.cc", NULL, 900000u, 0},
    {"runtime", "/toolchain/tests/hosted_i386_runtime_contract.cc", NULL, 360000u, SDK_COMPILE_GNU},
};

static const sdk_contract_compile_t *sdk_find_compile(const char *role) {
    size_t index;
    for (index = 0u; index < sizeof(sdk_contract_compiles) / sizeof(sdk_contract_compiles[0]); index++) {
        if (strcmp(role, sdk_contract_compiles[index].role) == 0) {
            return &sdk_contract_compiles[index];
        }
    }
    return NULL;
}

static const sdk_contract_link_t *sdk_find_link(const char *role) {
    size_t index;
    for (index = 0u; index < sizeof(sdk_contract_links) / sizeof(sdk_contract_links[0]); index++) {
        if (strcmp(role, sdk_contract_links[index].role) == 0) {
            return &sdk_contract_links[index];
        }
    }
    return NULL;
}

static int sdk_path(char *path, size_t capacity, const char *parent, const char *name) {
    int count = snprintf(path, capacity, "%s/%s", parent, name);
    return count > 0 && (size_t)count < capacity;
}

static int sdk_relative_path_valid(const char *path) {
    return cupid_contract_logical_path_valid((const unsigned char *)path, strlen(path));
}

static int sdk_freeze_stage_input(cupidbuild_host_transaction_t *transaction,
                                  const char *root, const char *directory, const char *name,
                                  int tool_index, const char **frozen) {
    char path[SDK_PATH_BYTES];
    unsigned char *bytes;
    size_t size = 0u;
    int valid;
    int count = snprintf(path, sizeof(path), "%s/%s/%s", root, directory, name);
    if (count <= 0 || (size_t)count >= sizeof(path) ||
        !cupidbuild_host_freeze_input(transaction, path, name, frozen, NULL)) {
        fprintf(stderr, "SDK contract stage: cannot freeze %s/%s\n", directory, name);
        return 0;
    }
    bytes = cupidbuild_host_read_frozen_input(transaction, *frozen, SDK_IMAGE_BYTES, &size);
    if (tool_index >= 0) {
#if defined(_WIN32)
        valid = cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_PE32,
                                                     (size_t)tool_index, 1, 4) ||
                cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_PE32,
                                                     (size_t)tool_index, 1, 5);
#else
        valid = cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_ELF32,
                                                     (size_t)tool_index, 1, 0);
#endif
        valid = valid && cupidbuild_host_make_input_executable(transaction, *frozen);
    } else {
        valid = cupidbuild_validate_compiler_object_bytes(bytes, size);
    }
    free(bytes);
    if (!valid) {
        fprintf(stderr, "SDK contract stage: invalid staged input %s/%s\n", directory, name);
    }
    return valid;
}

static int sdk_sha256_matches_hex(const unsigned char sha256[32], byte_slice_t digest) {
    const char *hex = "0123456789abcdef";
    size_t index;
    if (digest.size != 64u) {
        return 0;
    }
    for (index = 0u; index < 32u; index++) {
        if (digest.bytes[index * 2u] != hex[sha256[index] >> 4u] ||
            digest.bytes[index * 2u + 1u] != hex[sha256[index] & 15u]) {
            return 0;
        }
    }
    return 1;
}

static int sdk_snapshot_matches_digest(const cupidbuild_host_snapshot_t *snapshot,
                                       const char *digest) {
    byte_slice_t encoded = {(const unsigned char *)digest, strlen(digest)};
    return sdk_sha256_matches_hex(snapshot->sha256, encoded);
}

static void sdk_encode_digest(const unsigned char digest[32], char encoded[65]) {
    const char *hex = "0123456789abcdef";
    size_t index;
    for (index = 0u; index < 32u; index++) {
        encoded[index * 2u] = hex[digest[index] >> 4u];
        encoded[index * 2u + 1u] = hex[digest[index] & 15u];
    }
    encoded[64] = '\0';
}

static int sdk_print_digest(const unsigned char digest[32]) {
    char encoded[65];
    sdk_encode_digest(digest, encoded);
    return puts(encoded) != EOF && fflush(stdout) == 0;
}

typedef struct {
    cupidbuild_host_transaction_t *transaction;
    uint64_t offset;
} sdk_candidate_writer_t;

static void sdk_put_u32(unsigned char *bytes, uint32_t value) {
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8u);
    bytes[2] = (unsigned char)(value >> 16u);
    bytes[3] = (unsigned char)(value >> 24u);
}

static int sdk_write_bytes(sdk_candidate_writer_t *writer, const unsigned char *bytes, size_t size) {
    if (!cupidbuild_host_candidate_store_write(writer->transaction, writer->offset, bytes, size)) {
        return 0;
    }
    writer->offset += size;
    return 1;
}

static int sdk_bundle_copy_source(void *context, uint64_t offset, const unsigned char *bytes,
                                  size_t size) {
    const sdk_candidate_writer_t *writer = (const sdk_candidate_writer_t *)context;
    return cupidbuild_host_candidate_store_write(writer->transaction, writer->offset + offset,
                                                 bytes, size);
}

static int sdk_bundle_read_row(error_context_t *error, binary_reader_t *reader, byte_slice_t *path,
                               uint32_t *size, byte_slice_t *sha256) {
    return cupid_contract_binary_read_slice(error, reader, path) &&
           cupid_contract_binary_read_u32(error, reader, size) &&
           cupid_contract_binary_read_slice(error, reader, sha256);
}

static int sdk_source_name_valid(byte_slice_t path) {
    size_t index;
    if (path.size > SDK_BUNDLE_PATH_BYTES || !cupid_contract_logical_path_valid(path.bytes, path.size)) {
        return 0;
    }
    for (index = 0u; index < path.size; index++) {
        unsigned char byte = path.bytes[index];
        if (byte < 32u || byte >= 127u || byte == (unsigned char)':') {
            return 0;
        }
    }
    return 1;
}

static int sdk_bundle_measure(binary_reader_t reader, uint32_t count, uint32_t *extent,
                              error_context_t *error) {
    char previous[SDK_BUNDLE_PATH_BYTES + 1u] = "";
    char logical[sizeof(previous)];
    uint32_t index;
    uint32_t total = SDK_BUNDLE_HEADER_BYTES;
    for (index = 0u; index < count; index++) {
        byte_slice_t path;
        byte_slice_t sha256;
        uint32_t size;
        if (!sdk_bundle_read_row(error, &reader, &path, &size, &sha256)) {
            return 0;
        }
        if (sha256.size != 32u || !sdk_source_name_valid(path)) {
            return cupid_contract_set_error(error, "invalid source path or digest");
        }
        (void)memcpy(logical, path.bytes, path.size);
        logical[path.size] = '\0';
        if (strcmp(previous, logical) >= 0) {
            return cupid_contract_set_error(error, "source paths must be sorted and unique");
        }
        (void)memcpy(previous, logical, path.size + 1u);
        if (9u + path.size > SDK_IMAGE_BYTES - total ||
            size > SDK_IMAGE_BYTES - total - 9u - path.size) {
            return cupid_contract_set_error(error, "source bundle exceeds its byte limit");
        }
        total += 9u + (uint32_t)path.size + size;
    }
    if (reader.position != reader.size) {
        return cupid_contract_set_error(error, "source bundle request has trailing input");
    }
    *extent = total;
    return 1;
}

static int sdk_bundle_capture_sources(binary_reader_t *reader, uint32_t count,
                                      cupidbuild_host_observer_t *observer,
                                      const char *directory, sdk_candidate_writer_t *writer,
                                      error_context_t *error) {
    unsigned char header[SDK_BUNDLE_HEADER_BYTES] = "CUPSRC1\n";
    unsigned char row[9u];
    char observed_path[sizeof("source/") + SDK_BUNDLE_PATH_BYTES];
    size_t prefix = strlen(directory);
    char *logical = observed_path + prefix;
    uint32_t index;
    (void)memcpy(observed_path, directory, prefix);
    sdk_put_u32(header + 8u, count);
    if (!sdk_write_bytes(writer, header, sizeof(header))) {
        return 0;
    }
    row[8] = '/';
    for (index = 0u; index < count; index++) {
        byte_slice_t path;
        byte_slice_t sha256;
        uint32_t size;
        cupidbuild_host_stream_observation_t observed;
        if (!sdk_bundle_read_row(error, reader, &path, &size, &sha256)) {
            return 0;
        }
        (void)memcpy(logical, path.bytes, path.size);
        logical[path.size] = '\0';
        sdk_put_u32(row, (uint32_t)path.size + 1u);
        sdk_put_u32(row + 4u, size);
        if (!sdk_write_bytes(writer, row, sizeof(row)) ||
            !sdk_write_bytes(writer, path.bytes, path.size)) {
            return 0;
        }
        if (!cupidbuild_host_observer_file_stream(observer, observed_path, size,
                                                  sdk_bundle_copy_source, writer, &observed) ||
            observed.size != size || memcmp(observed.sha256, sha256.bytes, sha256.size) != 0) {
            fprintf(stderr, "SDK source bundle: cannot capture expected input %s\n", logical);
            return 0;
        }
        writer->offset += size;
    }
    return 1;
}

static const char sdk_source_bundle[] = "sdk-contracts.cupsrc";

static int sdk_make_source_bundle(const char *root, const char *request_digest,
                                  const char *checkout, unsigned char bundle_digest[32]) {
    char request_path[SDK_PATH_BYTES];
    char message[128] = "";
    error_context_t error = {message, sizeof(message), 0};
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_host_observer_t *sources = NULL;
    cupidbuild_host_snapshot_t request;
    cupidbuild_host_snapshot_t candidate;
    sdk_candidate_writer_t writer;
    binary_reader_t reader;
    const char *frozen;
    unsigned char *bytes = NULL;
    size_t size = 0u;
    uint32_t count;
    uint32_t extent;
    int changed = 0;
    int ok = 0;
    int transaction_closed;
    int observer_closed;
    if (!sdk_path(request_path, sizeof(request_path), root, "sdk-contracts.request") ||
        !cupidbuild_host_publication_transaction_open_bounded(root, sdk_source_bundle,
                                                              SDK_IMAGE_BYTES, &transaction) ||
        !cupidbuild_host_freeze_input_bounded(transaction, request_path, "sources.request",
                                              SDK_BUNDLE_REQUEST_BYTES, &frozen, &request)) {
        goto done;
    }
    if (!sdk_snapshot_matches_digest(&request, request_digest)) {
        (void)cupid_contract_set_error(&error, "frozen source bundle request digest changed");
        goto done;
    }
    bytes = cupidbuild_host_read_frozen_input(transaction, frozen, SDK_BUNDLE_REQUEST_BYTES, &size);
    if (bytes == NULL || size < SDK_BUNDLE_HEADER_BYTES || memcmp(bytes, "CUPSRQ1\n", 8u) != 0) {
        (void)cupid_contract_set_error(&error, "invalid source bundle request header");
        goto done;
    }
    reader.bytes = bytes;
    reader.size = size;
    reader.position = 8u;
    if (!cupid_contract_binary_read_u32(&error, &reader, &count) ||
        count == 0u || count > SDK_BUNDLE_INPUTS) {
        (void)cupid_contract_set_error(&error, "source bundle input count is out of range");
        goto done;
    }
    if (!sdk_bundle_measure(reader, count, &extent, &error) ||
        !cupidbuild_host_candidate_store_open(transaction, extent) ||
        !cupidbuild_host_observer_open(root, &observer) ||
        (checkout != NULL && !cupidbuild_host_observer_open(checkout, &sources))) {
        goto done;
    }
    writer.transaction = transaction;
    writer.offset = 0u;
    ok = sdk_bundle_capture_sources(&reader, count, sources ? sources : observer,
                                     sources ? "" : "source/", &writer, &error) &&
         writer.offset == extent &&
         cupidbuild_host_transaction_borrow_observer(transaction, observer) &&
         (!sources || cupidbuild_host_transaction_borrow_external_source_observer(transaction, sources)) &&
         cupidbuild_host_candidate_store_finish(transaction, &candidate) &&
         cupidbuild_host_require_candidate(transaction, &candidate) &&
         cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    if (!ok) {
        fprintf(stderr, "SDK source bundle: %s\n",
                error.has_error ? message : cupidbuild_host_error(transaction));
    }
    free(bytes);
    transaction_closed = cupidbuild_host_transaction_close(transaction);
    observer_closed = cupidbuild_host_observer_close(observer);
    if (!cupidbuild_host_observer_close(sources) || !transaction_closed || !observer_closed) {
        fprintf(stderr, "SDK source bundle: cleanup failed\n");
        return 0;
    }
    if (ok) {
        memcpy(bundle_digest, candidate.sha256, 32u);
    }
    return ok;
}

typedef struct {
    sdk_candidate_writer_t *writer;
    byte_slice_t name;
    uint32_t pairs;
    uint32_t size;
    char path[SDK_AUTHOR_PATH_BYTES];
} sdk_author_side_t;

typedef struct {
    byte_slice_t names[SDK_AUTHOR_OBSERVATIONS];
    size_t first;
    uint32_t count;
} sdk_author_observations_t;

typedef struct {
    sdk_author_observations_t files;
    uint64_t sizes[SEED_ARTIFACT_COUNT];
    byte_slice_t digests[SEED_ARTIFACT_COUNT];
    unsigned char *manifest;
    uint64_t manifest_size;
} sdk_author_seed_t;

typedef struct {
    sdk_author_side_t sides[SDK_AUTHOR_PAIRS * 2u];
    sdk_author_observations_t observations[SDK_AUTHOR_OBSERVATION_LANES];
    sdk_author_seed_t seed;
    char *observation_paths[SDK_AUTHOR_OBSERVATION_LIMIT];
    cupidbuild_host_retained_stream_request_t reads[SDK_AUTHOR_FILE_LIMIT];
    cupidbuild_host_stream_observation_t observed[SDK_AUTHOR_FILE_LIMIT];
    size_t observation_count;
    size_t count;
    uint64_t extent;
    uint64_t pair_offset;
} sdk_author_plan_t;

static int sdk_author_token(byte_slice_t value, int allow_dot) {
    size_t index;
    if (value.size == 0u || value.size >= SDK_AUTHOR_NAME_BYTES || value.bytes[0] == '.') {
        return 0;
    }
    for (index = 0u; index < value.size; index++) {
        unsigned char character = value.bytes[index];
        if ((character < 'a' || character > 'z') && (character < '0' || character > '9') &&
            character != '_' && character != '-' && (!allow_dot || character != '.')) {
            return 0;
        }
    }
    return 1;
}

static int sdk_author_write_u32(sdk_candidate_writer_t *writer, uint32_t value) {
    unsigned char bytes[4];
    sdk_put_u32(bytes, value);
    return sdk_write_bytes(writer, bytes, sizeof(bytes));
}

static char *sdk_author_add_observation(sdk_author_plan_t *plan, const char *directory,
                                        byte_slice_t name) {
    size_t prefix = strlen(directory);
    size_t slot = plan->observation_count;
    char *path = (char *)malloc(prefix + name.size + 1u);
    if (path == NULL) {
        return NULL;
    }
    memcpy(path, directory, prefix);
    memcpy(path + prefix, name.bytes, name.size);
    path[prefix + name.size] = '\0';
    plan->observation_paths[slot] = path;
    plan->observation_count++;
    plan->reads[slot] = (cupidbuild_host_retained_stream_request_t){path, SDK_IMAGE_BYTES, NULL, NULL};
    plan->extent += 4u + name.size + 4u + 8u + 4u + 64u;
    return path;
}

static int sdk_author_capture_observations(binary_reader_t *reader, sdk_author_plan_t *plan,
                                           size_t lane, cupidbuild_host_observer_t *observer,
                                           const char *directory, error_context_t *error) {
    sdk_author_observations_t *records = &plan->observations[lane];
    const char *logical_paths[SDK_AUTHOR_OBSERVATIONS];
    cupidbuild_host_file_observation_t metadata[SDK_AUTHOR_OBSERVATIONS];
    uint32_t count;
    size_t index;
    if (!cupid_contract_binary_read_u32(error, reader, &count) || count == 0u ||
        count > SDK_AUTHOR_OBSERVATIONS) {
        return cupid_contract_set_error(error, "observation count is out of range");
    }
    records->first = plan->observation_count;
    records->count = count;
    plan->extent += 4u;
    for (index = 0u; index < count; index++) {
        byte_slice_t *name = &records->names[index];
        char *path;
        if (!cupid_contract_binary_read_slice(error, reader, name) ||
            !(lane == 0u ? sdk_author_token(*name, 1) : sdk_source_name_valid(*name))) {
            return cupid_contract_set_error(error, "invalid observation path");
        }
        path = sdk_author_add_observation(plan, directory, *name);
        if (path == NULL) {
            return cupid_contract_set_error(error, "cannot retain observation path");
        }
        if (index != 0u && strcmp(logical_paths[index - 1u], path) >= 0) {
            return cupid_contract_set_error(error, "observation paths must be sorted and unique");
        }
        logical_paths[index] = path;
    }
    if (!cupidbuild_host_observer_files(observer, logical_paths, count, metadata)) {
        for (index = 0u; index < count; index++) {
            if (!metadata[index].observed) {
                fprintf(stderr, "SDK author request: cannot observe %s\n", logical_paths[index]);
                break;
            }
        }
        return 0;
    }
    return 1;
}

static int sdk_author_slice_matches(byte_slice_t value, const char *literal) {
    size_t length = strlen(literal);
    return value.size == length && memcmp(value.bytes, literal, length) == 0;
}

static int sdk_author_capture_seed(binary_reader_t *reader, byte_slice_t prefix,
                                   byte_slice_t *tail, sdk_author_plan_t *plan,
                                   cupidbuild_host_observer_t *observer, error_context_t *error) {
    static const char seed_directory[] = "manifest-author-seed/";
    sdk_author_seed_t *seed = &plan->seed;
    const char *paths[SEED_ARTIFACT_COUNT];
    cupidbuild_host_file_observation_t metadata[SEED_ARTIFACT_COUNT];
    binary_reader_t context = {prefix.bytes, prefix.size, 8u};
    size_t start = reader->position;
    byte_slice_t snapshot;
    byte_slice_t seed_path;
    byte_slice_t manifest_digest;
    byte_slice_t plan_digest;
    unsigned char sha256[32];
    uint32_t count;
    size_t index;
    if (!cupid_contract_binary_read_slice(error, reader, &snapshot) || snapshot.size != 64u ||
        !cupid_contract_binary_read_slice(error, reader, &seed_path) ||
        !sdk_author_slice_matches(seed_path, "bootstrap/seeds/i386-linux/manifest.json")) {
        return cupid_contract_set_error(error, "invalid author seed path or bootstrap snapshot");
    }
    *tail = (byte_slice_t){reader->bytes + start, reader->position - start};
    if (!cupid_contract_binary_read_slice(error, &context, &manifest_digest) ||
        !cupid_contract_binary_read_slice(error, &context, &plan_digest) || plan_digest.size != 64u ||
        !cupid_contract_binary_read_u32(error, &context, &count) || count != SEED_ARTIFACT_COUNT) {
        return cupid_contract_set_error(error, "invalid captured author seed context");
    }
    if (!cupidbuild_host_observer_file(observer, "manifest-author-seed/manifest.json",
                                      SDK_AUTHOR_PLAN_BYTES, &seed->manifest, &seed->manifest_size)) {
        return cupid_contract_set_error(error, "cannot observe frozen author seed manifest");
    }
    cupidbuild_host_sha256_bytes(seed->manifest, (size_t)seed->manifest_size, sha256);
    if (!sdk_sha256_matches_hex(sha256, manifest_digest)) {
        return cupid_contract_set_error(error, "frozen author seed manifest digest changed");
    }
    seed->files.first = plan->observation_count;
    seed->files.count = count;
    plan->extent += 4u + seed->manifest_size + 4u;
    for (index = 0u; index < count; index++) {
        byte_slice_t *name = &seed->files.names[index];
        size_t role;
        if (!cupid_contract_binary_read_slice(error, &context, name) ||
            !cupid_contract_binary_read_u64(error, &context, &seed->sizes[index]) ||
            seed->sizes[index] == 0u || seed->sizes[index] > SDK_IMAGE_BYTES ||
            !cupid_contract_binary_read_slice(error, &context, &seed->digests[index]) ||
            seed->digests[index].size != 64u) {
            return cupid_contract_set_error(error, "invalid captured author seed file");
        }
        for (role = 0u; role < SEED_ARTIFACT_COUNT; role++) {
            if (sdk_author_slice_matches(*name, cupid_contract_seed_files[role])) {
                break;
            }
        }
        if (role == SEED_ARTIFACT_COUNT) {
            return cupid_contract_set_error(error, "invalid captured author seed file name");
        }
        paths[index] = sdk_author_add_observation(plan, seed_directory, *name);
        if (paths[index] == NULL || (index != 0u && strcmp(paths[index - 1u], paths[index]) >= 0)) {
            return cupid_contract_set_error(error, "cannot retain sorted, unique author seed paths");
        }
    }
    if (context.position != context.size) {
        return cupid_contract_set_error(error, "captured author seed context has trailing input");
    }
    return cupidbuild_host_observer_files(observer, paths, count, metadata);
}

static int sdk_author_write_observations(sdk_candidate_writer_t *writer,
                                         const sdk_author_observations_t *records,
                                         const cupidbuild_host_stream_observation_t *observed) {
    static const char hex[] = "0123456789abcdef";
    size_t index;
    if (!sdk_author_write_u32(writer, records->count)) {
        return 0;
    }
    for (index = 0u; index < records->count; index++) {
        const byte_slice_t *name = &records->names[index];
        const cupidbuild_host_stream_observation_t *file = &observed[records->first + index];
        unsigned char digest[64];
        size_t byte;
        for (byte = 0u; byte < sizeof(file->sha256); byte++) {
            digest[byte * 2u] = (unsigned char)hex[file->sha256[byte] >> 4u];
            digest[byte * 2u + 1u] = (unsigned char)hex[file->sha256[byte] & 15u];
        }
        if (!sdk_author_write_u32(writer, (uint32_t)name->size) ||
            !sdk_write_bytes(writer, name->bytes, name->size) || !sdk_author_write_u32(writer, 1u) ||
            !sdk_author_write_u32(writer, (uint32_t)file->size) ||
            !sdk_author_write_u32(writer, (uint32_t)(file->size >> 32u)) ||
            !sdk_author_write_u32(writer, sizeof(digest)) || !sdk_write_bytes(writer, digest, sizeof(digest))) {
            return 0;
        }
    }
    return 1;
}

static int sdk_author_stream_side(void *context, uint64_t offset, const unsigned char *bytes,
                                  size_t size) {
    const sdk_author_side_t *side = (const sdk_author_side_t *)context;
    sdk_candidate_writer_t *writer = side->writer;
    if (offset == 0u) {
        if (side->pairs != 0u && !sdk_author_write_u32(writer, side->pairs)) {
            return 0;
        }
        if (side->name.size != 0u &&
            (!sdk_author_write_u32(writer, (uint32_t)side->name.size) ||
             !sdk_write_bytes(writer, side->name.bytes, side->name.size))) {
            return 0;
        }
        if (!sdk_author_write_u32(writer, 1u) || !sdk_author_write_u32(writer, side->size)) {
            return 0;
        }
    }
    return sdk_write_bytes(writer, bytes, size);
}

static int sdk_author_capture_lane(binary_reader_t *reader, sdk_author_plan_t *plan,
                                   cupidbuild_host_observer_t *observer,
                                   sdk_candidate_writer_t *writer, const char *directory,
                                   const char *suffix, error_context_t *error) {
    static const char *const stages[] = {"three", "four"};
    size_t suffix_size = strlen(suffix);
    uint32_t count;
    uint32_t row;
    if (!cupid_contract_binary_read_u32(error, reader, &count) || count == 0u ||
        count > SDK_AUTHOR_PAIRS - plan->count / 2u) {
        return cupid_contract_set_error(error, "stage pair count is out of range");
    }
    plan->extent += 4u;
    for (row = 0u; row < count; row++) {
        byte_slice_t name;
        byte_slice_t file;
        size_t index;
        char leaf[SDK_AUTHOR_NAME_BYTES];
        if (!cupid_contract_binary_read_slice(error, reader, &name) ||
            !cupid_contract_binary_read_slice(error, reader, &file) ||
            !sdk_author_token(name, 0) || !sdk_author_token(file, 1) ||
            file.size <= suffix_size ||
            memcmp(file.bytes + file.size - suffix_size, suffix, suffix_size) != 0) {
            return cupid_contract_set_error(error, "invalid stage pair name or file");
        }
        memcpy(leaf, file.bytes, file.size);
        leaf[file.size] = '\0';
        plan->extent += 4u + name.size;
        for (index = 0u; index < sizeof(stages) / sizeof(stages[0]); index++) {
            sdk_author_side_t *side = &plan->sides[plan->count];
            uint64_t size;
            int length = snprintf(side->path, sizeof(side->path), "%s%s/%s",
                                  directory, stages[index], leaf);
            if (length <= 0 || (size_t)length >= sizeof(side->path) ||
                !cupidbuild_host_observer_file(observer, side->path, SDK_IMAGE_BYTES, NULL, &size) ||
                size == 0u || size > SDK_IMAGE_BYTES) {
                fprintf(stderr, "SDK author request: cannot capture %s\n", side->path);
                return cupid_contract_set_error(error, "stage file is unavailable or has an invalid size");
            }
            plan->extent += 8u + size;
            if (plan->extent > SDK_AUTHOR_REQUEST_BYTES) {
                return cupid_contract_set_error(error, "author request exceeds its byte limit");
            }
            side->writer = writer;
            side->size = (uint32_t)size;
            if (index == 0u) {
                side->name = name;
                side->pairs = row == 0u ? count : 0u;
            }
            plan->reads[plan->observation_count + plan->count++] = (cupidbuild_host_retained_stream_request_t){
                side->path, size, sdk_author_stream_side, side
            };
        }
    }
    return 1;
}

static int sdk_author_stream_request(sdk_author_plan_t *plan, byte_slice_t prefix, byte_slice_t tail,
                                      cupidbuild_host_observer_t *observer,
                                      cupidbuild_host_observer_t *sources,
                                      sdk_candidate_writer_t *writer, error_context_t *error) {
    const sdk_author_seed_t *seed = &plan->seed;
    size_t index;
    /* Hash observations and stream pairs under one retained capture. Fill the
     * reserved prefix once the observation digests are available. */
    writer->offset = plan->pair_offset;
    if (!cupidbuild_host_candidate_store_open(writer->transaction, plan->extent)) {
        return 0;
    }
    if (sources) {
        size_t first = plan->observations[1].first;
        size_t count = plan->observations[1].count + plan->observations[2].count;
        size_t tail_start = first + count;
        if (!cupidbuild_host_observer_files_stream_retained(
                sources, plan->reads + first, count, plan->observed + first) ||
            !cupidbuild_host_observer_files_stream_retained(observer, plan->reads, first, plan->observed) ||
            !cupidbuild_host_observer_files_stream_retained(observer, plan->reads + tail_start,
                plan->observation_count + plan->count - tail_start, plan->observed + tail_start)) {
            return 0;
        }
    } else if (!cupidbuild_host_observer_files_stream_retained(observer, plan->reads,
                   plan->observation_count + plan->count, plan->observed)) {
        return 0;
    }
    if (writer->offset != plan->extent) {
        return 0;
    }
    for (index = 0u; index < plan->count; index++) {
        if (plan->observed[plan->observation_count + index].size != plan->sides[index].size) {
            return 0;
        }
    }
    for (index = 0u; index < seed->files.count; index++) {
        const cupidbuild_host_stream_observation_t *file = &plan->observed[seed->files.first + index];
        if (file->size != seed->sizes[index] || !sdk_sha256_matches_hex(file->sha256, seed->digests[index])) {
            fprintf(stderr, "SDK author request: changed seed file %s\n",
                    plan->observation_paths[seed->files.first + index]);
            return cupid_contract_set_error(error, "frozen author seed observations differ");
        }
    }
    writer->offset = 0u;
    if (!sdk_write_bytes(writer, prefix.bytes, prefix.size)) {
        return 0;
    }
    for (index = 0u; index < SDK_AUTHOR_OBSERVATION_LANES; index++) {
        if (!sdk_author_write_observations(writer, &plan->observations[index], plan->observed)) {
            return 0;
        }
    }
    if (!sdk_write_bytes(writer, tail.bytes, tail.size)) {
        return 0;
    }
    if (seed->manifest != NULL &&
        (!sdk_author_write_u32(writer, (uint32_t)seed->manifest_size) ||
         !sdk_write_bytes(writer, seed->manifest, (size_t)seed->manifest_size) ||
         !sdk_author_write_observations(writer, &seed->files, plan->observed))) {
        return 0;
    }
    return writer->offset == plan->pair_offset;
}

static int sdk_make_author_request(const char *root, const char *digest, const char *checkout) {
    static const char *const directories[] = {
        "source/contract-stage-", "source/contract-stage-", "bootstrap/stage-", "bootstrap/stage-"
    };
    static const char *const suffixes[] = {".o", ".elf", ".o", ".elf"};
    char input_path[SDK_PATH_BYTES];
    char message[128] = "";
    error_context_t error = {message, sizeof(message), 0};
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_host_observer_t *sources = NULL;
    cupidbuild_host_snapshot_t input;
    cupidbuild_host_snapshot_t candidate;
    sdk_author_plan_t *plan = NULL;
    unsigned char *bytes = NULL;
    const char *frozen;
    size_t size;
    size_t lane;
    binary_reader_t reader;
    byte_slice_t prefix;
    byte_slice_t tail;
    sdk_candidate_writer_t writer;
    int changed;
    int capture_seed;
    int ok = 0;
    if (!sdk_path(input_path, sizeof(input_path), root, "sdk-author.plan") ||
        !cupidbuild_host_publication_transaction_open_bounded(
            root, "toolchain-manifest-author-request.bin", SDK_AUTHOR_REQUEST_BYTES, &transaction) ||
        !cupidbuild_host_freeze_input_bounded(transaction, input_path, "author.plan",
                                              SDK_AUTHOR_PLAN_BYTES, &frozen, &input)) {
        goto done;
    }
    if (!sdk_snapshot_matches_digest(&input, digest)) {
        (void)cupid_contract_set_error(&error, "frozen author plan digest changed");
        goto done;
    }
    bytes = cupidbuild_host_read_frozen_input(transaction, frozen, SDK_AUTHOR_PLAN_BYTES, &size);
    capture_seed = bytes != NULL && size >= 8u && memcmp(bytes, "CUPARQ3\n", 8u) == 0;
    if (!capture_seed && (bytes == NULL || size < 8u || memcmp(bytes, "CUPARQ2\n", 8u) != 0)) {
        (void)cupid_contract_set_error(&error, "invalid author plan header");
        goto done;
    }
    reader = (binary_reader_t){bytes, size, 8u};
    if (!cupid_contract_binary_read_slice(&error, &reader, &prefix) ||
        prefix.size < 8u || memcmp(prefix.bytes, "CUPMAN5\0", 8u) != 0) {
        (void)cupid_contract_set_error(&error, "invalid captured author prefix");
        goto done;
    }
    plan = (sdk_author_plan_t *)calloc(1u, sizeof(*plan));
    if (plan == NULL || !cupidbuild_host_observer_open(root, &observer) ||
        (checkout != NULL && !cupidbuild_host_observer_open(checkout, &sources))) {
        (void)cupid_contract_set_error(&error, "cannot retain author inputs");
        goto done;
    }
    writer = (sdk_candidate_writer_t){transaction, 0u};
    plan->extent = prefix.size;
    for (lane = 0u; lane < SDK_AUTHOR_OBSERVATION_LANES; lane++) {
        int from_checkout = sources && lane != 0u;
        const char *directory = from_checkout ? "" : lane == 0u ? "publication/" : "source/";
        if (!sdk_author_capture_observations(&reader, plan, lane,
                                             from_checkout ? sources : observer, directory, &error)) {
            goto done;
        }
    }
    if (capture_seed) {
        if (!sdk_author_capture_seed(&reader, prefix, &tail, plan, observer, &error)) {
            goto done;
        }
    } else if (!cupid_contract_binary_read_slice(&error, &reader, &tail) || tail.size == 0u) {
        (void)cupid_contract_set_error(&error, "invalid captured author tail");
        goto done;
    }
    plan->extent += tail.size;
    plan->pair_offset = plan->extent;
    for (lane = 0u; lane < sizeof(directories) / sizeof(directories[0]); lane++) {
        if (!sdk_author_capture_lane(&reader, plan, observer, &writer,
                                     directories[lane], suffixes[lane], &error)) {
            goto done;
        }
    }
    if (reader.position != reader.size) {
        (void)cupid_contract_set_error(&error, "author plan has trailing input");
        goto done;
    }
    ok = sdk_author_stream_request(plan, prefix, tail, observer, sources, &writer, &error) &&
         cupidbuild_host_transaction_borrow_observer(transaction, observer) &&
         (!sources || cupidbuild_host_transaction_borrow_external_source_observer(transaction, sources)) &&
         cupidbuild_host_candidate_store_finish(transaction, &candidate) &&
         cupidbuild_host_require_candidate(transaction, &candidate) &&
         cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    if (!ok) {
        const char *observation_error = observer != NULL ? cupidbuild_host_observer_error(observer) : "";
        fprintf(stderr, "SDK author request: %s\n", error.has_error ? message :
                (observation_error[0] != '\0' ? observation_error : cupidbuild_host_error(transaction)));
    }
    if (plan != NULL) {
        for (lane = 0u; lane < plan->observation_count; lane++) {
            free(plan->observation_paths[lane]);
        }
        free(plan->seed.manifest);
        free(plan);
    }
    free(bytes);
    if (!cupidbuild_host_transaction_close(transaction)) {
        ok = 0;
    }
    if (!cupidbuild_host_observer_close(observer)) {
        ok = 0;
    }
    if (!cupidbuild_host_observer_close(sources)) {
        ok = 0;
    }
    return ok;
}

static int sdk_run_author(const char *root) {
#if defined(_WIN32)
    const char *name = "toolchain-manifest-author.exe";
    const char *private_name = "author.exe";
#else
    const char *name = "toolchain-manifest-author.elf";
    const char *private_name = "author.elf";
#endif
    char directory[SDK_PATH_BYTES];
    char executable[SDK_PATH_BYTES];
    char request[SDK_PATH_BYTES];
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t output;
    cupidbuild_host_snapshot_t candidate;
    const char *tool;
    const char *arguments[3] = {"author", NULL, NULL};
    const char *error = NULL;
    unsigned char *bytes = NULL;
    size_t size = 0u;
    size_t offset;
    int changed;
    int ok = 0;
    if (!sdk_path(directory, sizeof(directory), root, "source/manifest-author-build") ||
        !sdk_path(executable, sizeof(executable), directory, name) ||
        !sdk_path(request, sizeof(request), root, "toolchain-manifest-author-request.bin") ||
        !cupidbuild_host_publication_transaction_open_bounded(
            root, "publication/manifest.json", SDK_AUTHOR_REPORT_BYTES, &transaction) ||
        !cupidbuild_host_freeze_input(transaction, executable, private_name, &tool, NULL) ||
        !cupidbuild_host_freeze_input_bounded(transaction, request, "author.request",
                                              SDK_AUTHOR_REQUEST_BYTES, &arguments[1], NULL)) {
        goto done;
    }
    bytes = cupidbuild_host_read_frozen_input(transaction, tool, SDK_IMAGE_BYTES, &size);
#if defined(_WIN32)
    if (!cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_PE32,
                                             SDK_STAGE_COMPILER, 1, 1)) {
#else
    if (!cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_ELF32, 0u, 1, 0)) {
#endif
        error = "invalid staged i386 author executable";
        goto done;
    }
    free(bytes);
    bytes = NULL;
    if (!cupidbuild_host_make_input_executable(transaction, tool) ||
        cupidbuild_host_run_to_private_output(transaction, tool, arguments, SDK_LINK_TIMEOUT) != 0 ||
        !cupidbuild_host_capture_private_output(transaction, &output, NULL)) {
        goto done;
    }
    if (output.size == 0u || output.size > SDK_AUTHOR_REPORT_BYTES) {
        error = "author output is empty or exceeds the report capacity";
        goto done;
    }
    size = (size_t)output.size;
    if (!cupidbuild_host_capture_private_output(transaction, NULL, &bytes) ||
        !cupidbuild_host_candidate_store_open(transaction, size)) {
        goto done;
    }
    for (offset = 0u; offset < size;) {
        size_t block = size - offset > 65536u ? 65536u : size - offset;
        if (!cupidbuild_host_candidate_store_write(transaction, offset, bytes + offset, block)) {
            goto done;
        }
        offset += block;
    }
    ok = cupidbuild_host_candidate_store_finish(transaction, &candidate) &&
         cupidbuild_host_require_private_output(transaction, &output) &&
         cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK manifest author: %s\n",
                error != NULL ? error : cupidbuild_host_error(transaction));
    }
    if (!cupidbuild_host_transaction_close(transaction)) {
        ok = 0;
    }
    return ok;
}

#if !defined(_WIN32)
static int sdk_check_runtime(const char *root, const char *contracts, const char *expected_digest,
                             unsigned char checked_digest[32]) {
    static const char expected_stdout[] = "printf-ok 7\nputs-ok\nfputs-ok\nruntime-ok\n";
    static const char expected_file[] = "ok -12 0000002A\n";
    static const char output_name[] = "runtime-contract.txt";
    static const char missing_name[] = "missing.txt";
    char program[SDK_PATH_BYTES];
    char anchor[SDK_PATH_BYTES];
    char output[SDK_PATH_BYTES];
    char missing[SDK_PATH_BYTES];
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_host_observer_t *output_observer = NULL;
    cupidbuild_host_entry_kind_t kind;
    cupidbuild_host_snapshot_t tool_snapshot;
    cupidbuild_host_snapshot_t stdout_snapshot;
    const char *tool;
    const char *arguments[3];
    unsigned char *bytes = NULL;
    unsigned char *stdout_bytes = NULL;
    unsigned char *file_bytes = NULL;
    uint64_t file_size = 0u;
    size_t size = 0u;
    int written = snprintf(program, sizeof(program), "%s/%s/cupidc-runtime-contract.elf", root, contracts);
    const char *error = "cannot prepare the checked runtime invocation";
    int ok = 0;
    int observer_closed;
    int output_observer_closed;
    int transaction_closed;
    if (written <= 0 || (size_t)written >= sizeof(program) ||
        !sdk_path(anchor, sizeof(anchor), contracts, "runtime.check") ||
        !sdk_path(output, sizeof(output), root, output_name) ||
        !sdk_path(missing, sizeof(missing), root, missing_name) ||
        !cupidbuild_host_publication_transaction_open_bounded(root, anchor, 64u, &transaction) ||
        !cupidbuild_host_freeze_input(transaction, program, "runtime.elf", &tool, &tool_snapshot) ||
        !cupidbuild_host_observer_open(root, &observer)) {
        goto done;
    }
    error = "the missing-file fixture must be absent";
    if (!cupidbuild_host_observer_source_path_kind(observer, missing_name, &kind)) {
        error = cupidbuild_host_observer_error(observer);
        goto done;
    }
    if (kind != CUPIDBUILD_ENTRY_NONE) {
        goto done;
    }
    error = "the runtime output fixture must be absent";
    if (!cupidbuild_host_source_missing(output)) {
        goto done;
    }
    error = "the staged runtime digest changed";
    if (expected_digest != NULL && !sdk_snapshot_matches_digest(&tool_snapshot, expected_digest)) {
        goto done;
    }
    error = "invalid staged i386 runtime executable";
    bytes = cupidbuild_host_read_frozen_input(transaction, tool, SDK_IMAGE_BYTES, &size);
    if (!cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_ELF32, 0u, 1, 0) ||
        !cupidbuild_host_make_input_executable(transaction, tool)) {
        goto done;
    }
    /* Give the runtime an ordinary file in the caller's private workspace. */
    arguments[0] = output;
    arguments[1] = missing;
    arguments[2] = NULL;
    error = "the runtime invocation did not complete cleanly";
    if (!cupidbuild_host_observer_require_source_unchanged(observer) ||
        !cupidbuild_host_require_publication_boundary(transaction) ||
        cupidbuild_host_run_to_private_output(transaction, tool, arguments, 60000u) != 0 ||
        !cupidbuild_host_capture_private_output(transaction, &stdout_snapshot, &stdout_bytes)) {
        goto done;
    }
    error = "the runtime output differs from the contract";
    if (stdout_snapshot.size != sizeof(expected_stdout) - 1u ||
        memcmp(stdout_bytes, expected_stdout, sizeof(expected_stdout) - 1u) != 0 ||
        !cupidbuild_host_observer_open(root, &output_observer) ||
        !cupidbuild_host_observer_file(output_observer, output_name, sizeof(expected_file) - 1u,
                                      &file_bytes, &file_size) ||
        file_size != sizeof(expected_file) - 1u ||
        memcmp(file_bytes, expected_file, sizeof(expected_file) - 1u) != 0) {
        goto done;
    }
    error = "the runtime invocation changed its checked boundary";
    ok = cupidbuild_host_observer_require_source_unchanged(observer) &&
         cupidbuild_host_observer_require_unchanged(output_observer) &&
         cupidbuild_host_require_private_output(transaction, &stdout_snapshot) &&
         cupidbuild_host_require_publication_boundary(transaction);
done:
    free(file_bytes);
    free(stdout_bytes);
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK runtime check: %s (%s)\n", error, cupidbuild_host_error(transaction));
    }
    output_observer_closed = cupidbuild_host_observer_close(output_observer);
    observer_closed = cupidbuild_host_observer_close(observer);
    transaction_closed = cupidbuild_host_transaction_close(transaction);
    if (!output_observer_closed || !observer_closed || !transaction_closed) {
        fprintf(stderr, "SDK runtime check: cannot close the checked invocation\n");
        return 0;
    }
    if (ok && checked_digest != NULL) {
        (void)memcpy(checked_digest, tool_snapshot.sha256, sizeof(tool_snapshot.sha256));
    }
    return ok;
}
#endif

static int sdk_compile_contract(const char *root, const char *stage, const char *contracts,
                                const char *bundle, const char *digest,
                                const sdk_contract_compile_t *plan) {
#if defined(_WIN32)
    const char *tool = "cupidc.exe";
#else
    const char *tool = "cupidc.elf";
#endif
    char destination[SDK_PATH_BYTES];
    char bundle_path[SDK_PATH_BYTES];
    char compiler_root[SDK_PATH_BYTES];
    const char *compiler;
    const char *frozen_bundle;
    const char *candidate_path;
    const char *separator;
    const char *arguments[24];
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t bundle_snapshot;
    cupidbuild_host_snapshot_t candidate;
    unsigned char *bytes = NULL;
    size_t count = 0u;
    int changed = 0;
    int ok = 0;
    const char *suffix = strcmp(plan->role, "as_elf") == 0 ? ".o" : "-contract.o";
    int written = snprintf(destination, sizeof(destination), "%s/%s%s", contracts, plan->role, suffix);
    if (written <= 0 || (size_t)written >= sizeof(destination) ||
        !sdk_path(bundle_path, sizeof(bundle_path), root, bundle)) {
        fprintf(stderr, "SDK contract compile: staged path is too long\n");
        return 0;
    }
    if (!cupidbuild_host_publication_transaction_open_bounded(root, destination,
                                                              SDK_IMAGE_BYTES, &transaction) ||
        !sdk_freeze_stage_input(transaction, root, stage, tool, SDK_STAGE_COMPILER, &compiler) ||
        !cupidbuild_host_freeze_input_bounded(transaction, bundle_path, "sources.cupsrc",
                                              SDK_IMAGE_BYTES, &frozen_bundle, &bundle_snapshot)) {
        goto done;
    }
    if (!sdk_snapshot_matches_digest(&bundle_snapshot, digest)) {
        fprintf(stderr, "SDK contract compile: frozen source bundle digest changed\n");
        goto done;
    }
    candidate_path = cupidbuild_host_candidate(transaction);
    separator = strrchr(candidate_path, '/');
    if (separator == NULL || separator == candidate_path ||
        (size_t)(separator - candidate_path) >= sizeof(compiler_root)) {
        fprintf(stderr, "SDK contract compile: invalid private output path\n");
        goto done;
    }
    (void)memcpy(compiler_root, candidate_path, (size_t)(separator - candidate_path));
    compiler_root[separator - candidate_path] = '\0';
    arguments[count++] = "--root";
    arguments[count++] = compiler_root;
    arguments[count++] = "--source-bundle";
    arguments[count++] = frozen_bundle;
    if ((plan->profile & SDK_COMPILE_WIN32) != 0u) {
        arguments[count++] = "-D";
        arguments[count++] = "_WIN32=1";
    }
    if ((plan->profile & SDK_COMPILE_WINDOWS_UTF8_RUNTIME) != 0u) {
        arguments[count++] = "-D";
        arguments[count++] = "CUPID_WINDOWS_UTF8=1";
    }
    if ((plan->profile & SDK_COMPILE_WINDOWS_UTF8_BUILD) != 0u) {
        arguments[count++] = "-D";
        arguments[count++] = "CUPID_WINDOWS_BUILD=1";
        arguments[count++] = "-D";
        arguments[count++] = "CUPID_WINDOWS_LONG_PATHS=1";
    }
    if ((plan->profile & SDK_COMPILE_GNU) != 0u) {
        arguments[count++] = "--gnu";
    }
    arguments[count++] = "-c";
    arguments[count++] = plan->source;
    arguments[count++] = "-I";
    arguments[count++] = "/toolchain";
    if (plan->extra_include != NULL) {
        arguments[count++] = "-I";
        arguments[count++] = plan->extra_include;
    }
    arguments[count++] = "--include-angle";
    arguments[count++] = "/toolchain/hosted/i386-linux/include";
    arguments[count++] = "-o";
    arguments[count++] = separator;
    arguments[count] = NULL;
    if (!cupidbuild_host_require_publication_boundary(transaction) ||
        cupidbuild_host_run(transaction, compiler, arguments, plan->timeout) != 0 ||
        !cupidbuild_host_capture_candidate(transaction, &candidate, &bytes)) {
        goto done;
    }
    if (!cupidbuild_validate_compiler_object_bytes(bytes, (size_t)candidate.size)) {
        fprintf(stderr, "SDK contract compile: invalid i386 object for %s\n", plan->role);
        goto done;
    }
    ok = cupidbuild_host_require_candidate(transaction, &candidate) &&
         cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK contract compile: %s\n", cupidbuild_host_error(transaction));
    }
    if (!cupidbuild_host_transaction_close(transaction)) {
        fprintf(stderr, "SDK contract compile: cannot close the compile transaction\n");
        ok = 0;
    }
    return ok;
}

static int sdk_link_contract(const char *root, const char *stage, const char *contracts,
                             const sdk_contract_link_t *plan) {
#if defined(_WIN32)
    const char *tool = "cupidld.exe";
#else
    const char *tool = "cupidld.elf";
#endif
    char destination[SDK_PATH_BYTES];
    char contract_object[64];
    const char *linker;
    const char *arguments[SDK_LINK_DEPENDENCIES + 13u] = {
        "--caller-owned-output", "-m", "elf_i386", "--text-address", "0x08048000",
        "--entry", "_start", "-o",
    };
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t candidate;
    unsigned char *bytes = NULL;
    size_t argument_count = 9u;
    size_t index;
    int changed = 0;
    int ok = 0;
    int name_count = snprintf(contract_object, sizeof(contract_object), "%s-contract.o", plan->role);
    if (name_count <= 0 || (size_t)name_count >= sizeof(contract_object) ||
        !sdk_path(destination, sizeof(destination), contracts, plan->image)) {
        fprintf(stderr, "SDK contract link: staged path is too long\n");
        return 0;
    }
    if (!cupidbuild_host_publication_transaction_open_bounded(root, destination,
                                                              SDK_IMAGE_BYTES, &transaction) ||
        !sdk_freeze_stage_input(transaction, root, stage, tool, SDK_STAGE_LINKER, &linker)) {
        goto done;
    }
    arguments[8] = cupidbuild_host_candidate(transaction);
    if (!sdk_freeze_stage_input(transaction, root, stage, "start.o", SDK_STAGE_OBJECT,
                                &arguments[argument_count++]) ||
        !sdk_freeze_stage_input(transaction, root, contracts, contract_object, SDK_STAGE_OBJECT,
                                &arguments[argument_count++])) {
        goto done;
    }
    for (index = 0u; plan->dependencies[index] != NULL; index++) {
        const char *object = plan->dependencies[index];
        const char *suffix = "-contract.o";
        size_t length = strlen(object);
        int local = strcmp(object, "as_elf.o") == 0 ||
                    (length > strlen(suffix) && strcmp(object + length - strlen(suffix), suffix) == 0);
        const char *directory = local ? contracts : stage;
        if (!sdk_freeze_stage_input(transaction, root, directory, object, SDK_STAGE_OBJECT,
                                    &arguments[argument_count++])) {
            goto done;
        }
    }
    if (!sdk_freeze_stage_input(transaction, root, stage, "runtime.o", SDK_STAGE_OBJECT,
                                &arguments[argument_count++])) {
        goto done;
    }
    arguments[argument_count] = NULL;
    if (!cupidbuild_host_require_publication_boundary(transaction) ||
        cupidbuild_host_run(transaction, linker, arguments, SDK_LINK_TIMEOUT) != 0 ||
        !cupidbuild_host_capture_candidate(transaction, &candidate, &bytes)) {
        goto done;
    }
    if (!cupidbuild_validate_seed_image_bytes(bytes, (size_t)candidate.size,
                                             CUPIDBUILD_SEED_ELF32, 0u, 1, 0)) {
        fprintf(stderr, "SDK contract link: invalid static i386 image for %s\n", plan->role);
        goto done;
    }
    ok = cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK contract link: %s\n", cupidbuild_host_error(transaction));
    }
    if (!cupidbuild_host_transaction_close(transaction)) {
        fprintf(stderr, "SDK contract link: cannot close the link transaction\n");
        ok = 0;
    }
    return ok;
}

static int sdk_stage_artifact(const char *root, const char *directory, const char *source,
                              const char *name) {
    char live[SDK_PATH_BYTES];
    char output[96];
    const char *frozen;
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t previous;
    cupidbuild_host_snapshot_t input;
    cupidbuild_host_snapshot_t candidate;
    unsigned char *block = NULL;
    const char *error = NULL;
    unsigned long long offset = 0u;
    int ok = 0;
    int count = snprintf(live, sizeof(live), "%s/%s/%s", root, directory, source);
    if (count <= 0 || (size_t)count >= sizeof(live) ||
        !sdk_path(output, sizeof(output), "publication", name)) {
        fprintf(stderr, "SDK publication staging: path is too long for %s\n", name);
        return 0;
    }
    if (!cupidbuild_host_publication_transaction_open_bounded(root, output,
                                                              SDK_IMAGE_BYTES, &transaction) ||
        !cupidbuild_host_freeze_previous_output(transaction, "previous", NULL, &previous)) {
        goto done;
    }
    if (previous.present) {
        error = "destination already exists";
        goto done;
    }
    if (!cupidbuild_host_freeze_input_bounded(transaction, live, "artifact",
                                              SDK_IMAGE_BYTES, &frozen, &input)) {
        goto done;
    }
    if (input.size == 0u) {
        error = "source is empty";
        goto done;
    }
    block = (unsigned char *)malloc(65536u);
    if (block == NULL) {
        error = "cannot allocate the copy buffer";
        goto done;
    }
    if (!cupidbuild_host_candidate_store_open(transaction, input.size)) {
        goto done;
    }
    while (offset < input.size) {
        unsigned long long remaining = input.size - offset;
        size_t size = remaining > 65536u ? 65536u : (size_t)remaining;
        if (!cupidbuild_host_read_frozen_input_range(transaction, frozen, offset, block, size) ||
            !cupidbuild_host_candidate_store_write(transaction, offset, block, size)) {
            goto done;
        }
        offset += size;
    }
    if (!cupidbuild_host_candidate_store_finish(transaction, &candidate)) {
        goto done;
    }
    if (candidate.size != input.size || memcmp(candidate.sha256, input.sha256, sizeof(input.sha256))) {
        error = "staged bytes differ from the source";
        goto done;
    }
    ok = cupidbuild_host_publish(transaction);
done:
    free(block);
    if (!ok) {
        fprintf(stderr, "SDK publication staging: %s: %s\n", name,
                error != NULL ? error : cupidbuild_host_error(transaction));
    }
    if (!cupidbuild_host_transaction_close(transaction)) {
        fprintf(stderr, "SDK publication staging: cannot close the copy for %s\n", name);
        ok = 0;
    }
    return ok;
}

static int sdk_stage_publication(const char *root) {
    static const char *const tools[] = {
        "cupidasm.elf", "cupiddis.elf", "cupidld.elf", "cupidobj.elf", "cupidc.elf", "cupidbuild.elf",
    };
    cupidbuild_host_observer_t *observer = NULL;
    size_t index;
    int empty = cupidbuild_host_observer_open(root, &observer) &&
                cupidbuild_host_observer_directory(observer, "publication", NULL, 0u);
    if (!cupidbuild_host_observer_close(observer) || !empty) {
        fprintf(stderr, "SDK publication staging requires an empty private publication directory\n");
        return 0;
    }
    /* The caller discards this private directory if any copy fails. */
    for (index = 0u; index < sizeof(sdk_contract_links) / sizeof(sdk_contract_links[0]); index++) {
        const char *image = sdk_contract_links[index].image;
        if (!sdk_stage_artifact(root, "source/contract-stage-four", image, image)) {
            return 0;
        }
    }
    for (index = 0u; index < sizeof(tools) / sizeof(tools[0]); index++) {
        char name[64];
        int count = snprintf(name, sizeof(name), "cupidc-%s", tools[index]);
        if (count <= 0 || (size_t)count >= sizeof(name) ||
            !sdk_stage_artifact(root, "bootstrap/stage-four", tools[index], name)) {
            return 0;
        }
    }
    return 1;
}

#if defined(CUPID_SDK_STAGE_I386)
static const char sdk_author_stage[] = "bootstrap/stage-four";
static const char sdk_author_output[] = "source/manifest-author-build";
static const sdk_contract_compile_t sdk_author_compile = {
    "manifest-author", "/toolchain/tests/toolchain_manifest_contract.cc", NULL, 900000u, 0u,
};

static int sdk_assemble_author_start(const char *root, const char *source, const char *object,
                                     const char *digest, const char *checkout) {
    char startup[SDK_PATH_BYTES];
    char output[SDK_PATH_BYTES];
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_host_observer_t *sources = NULL;
    cupidbuild_host_snapshot_t input;
    cupidbuild_host_snapshot_t candidate;
    const char *assembler;
    const char *frozen;
    const char *arguments[] = {"--caller-owned-output", "-f", "elf32", "-o", NULL, NULL, NULL};
    unsigned char *bytes = NULL;
    int changed;
    int ok = 0;
    if (!sdk_path(output, sizeof(output), sdk_author_output, object) ||
        !cupidbuild_host_publication_transaction_open_bounded(root, output, SDK_IMAGE_BYTES,
                                                              &transaction) ||
        !sdk_freeze_stage_input(transaction, root, sdk_author_stage, "cupidasm.elf",
                                SDK_STAGE_ASSEMBLER, &assembler)) {
        goto done;
    }
    if (checkout) {
        const char *logical = source + sizeof("source/") - 1u;
        uint64_t size;
        if (!cupidbuild_host_observer_open(root, &observer) ||
            !cupidbuild_host_observer_open(checkout, &sources) ||
            !cupidbuild_host_observer_file(sources, logical, 0u, NULL, &size) ||
            !cupidbuild_host_transaction_borrow_observer(transaction, observer) ||
            !cupidbuild_host_transaction_borrow_external_source_observer(transaction, sources) ||
            !cupidbuild_host_freeze_external_input(transaction, sources, logical,
                                                 "tool_start.asm", 65536u, &frozen, &input)) {
            goto done;
        }
    } else if (!sdk_path(startup, sizeof(startup), root, source) ||
               !cupidbuild_host_freeze_input_bounded(transaction, startup, "tool_start.asm", 65536u,
                                                     &frozen, &input)) {
        goto done;
    }
    if (!sdk_snapshot_matches_digest(&input, digest)) {
        fprintf(stderr, "SDK manifest author: frozen Windows startup digest changed\n");
        goto done;
    }
    arguments[4] = cupidbuild_host_candidate(transaction);
    arguments[5] = frozen;
    ok = cupidbuild_host_require_publication_boundary(transaction) &&
         cupidbuild_host_run(transaction, assembler, arguments, 120000u) == 0 &&
         cupidbuild_host_capture_candidate(transaction, &candidate, &bytes) &&
         cupidbuild_validate_compiler_object_bytes(bytes, (size_t)candidate.size) &&
         cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK manifest author startup: %s\n", cupidbuild_host_error(transaction));
    }
    if (!cupidbuild_host_transaction_close(transaction)) {
        ok = 0;
    }
    if (!cupidbuild_host_observer_close(sources)) {
        ok = 0;
    }
    return cupidbuild_host_observer_close(observer) && ok;
}

typedef struct {
    const char *directory;
    const char *name;
} sdk_pe_object_t;

static int sdk_link_author_pe(const char *root, const char *name, unsigned int role, int windows_plan,
                              const char *const *imports, size_t import_count,
                              const sdk_pe_object_t *objects, size_t object_count) {
    static const char *const options[] = {
        "--caller-owned-output", "-m", "i386pe", "--text-address", "0x00401000", "--entry", "_start"
    };
    const char *arguments[136];
    char output[SDK_PATH_BYTES];
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t candidate;
    const char *linker;
    unsigned char *bytes = NULL;
    size_t count = sizeof(options) / sizeof(options[0]);
    size_t index;
    int changed;
    int ok = 0;
    if (count + import_count + object_count + 3u > sizeof(arguments) / sizeof(arguments[0]) ||
        !sdk_path(output, sizeof(output), sdk_author_output, name) ||
        !cupidbuild_host_publication_transaction_open_bounded(root, output, SDK_IMAGE_BYTES,
                                                              &transaction) ||
        !sdk_freeze_stage_input(transaction, root, sdk_author_stage, "cupidld.elf",
                                SDK_STAGE_LINKER, &linker)) {
        goto done;
    }
    memcpy(arguments, options, sizeof(options));
    memcpy(arguments + count, imports, import_count * sizeof(imports[0]));
    count += import_count;
    arguments[count++] = "-o";
    arguments[count++] = cupidbuild_host_candidate(transaction);
    for (index = 0u; index < object_count; index++) {
        if (!sdk_freeze_stage_input(transaction, root, objects[index].directory, objects[index].name,
                                    SDK_STAGE_OBJECT, &arguments[count++])) {
            goto done;
        }
    }
    arguments[count] = NULL;
    if (!cupidbuild_host_require_publication_boundary(transaction) ||
        cupidbuild_host_run(transaction, linker, arguments, SDK_LINK_TIMEOUT) != 0 ||
        !cupidbuild_host_capture_candidate(transaction, &candidate, &bytes)) {
        goto done;
    }
    if (!cupidbuild_validate_seed_image_bytes(bytes, (size_t)candidate.size,
                                             CUPIDBUILD_SEED_PE32, role, 1, windows_plan)) {
        fprintf(stderr, "SDK manifest author: invalid static i386 PE32 image\n");
        goto done;
    }
    ok = cupidbuild_host_publish_if_changed(transaction, &changed);
done:
    free(bytes);
    if (!ok) {
        fprintf(stderr, "SDK manifest author link: %s\n", cupidbuild_host_error(transaction));
    }
    return cupidbuild_host_transaction_close(transaction) && ok;
}

typedef struct {
    const char *root;
    const char *bundle;
    const char *digest;
    const char *startup_digest;
    const char *checkout;
} sdk_pe_author_request_t;

static int sdk_run_pe_author_input(const void *context, size_t index) {
    static const sdk_contract_compile_t runtime = {
        "manifest-author-runtime", "/toolchain/hosted/i386-windows/runtime.cc", NULL,
        900000u, SDK_COMPILE_GNU | SDK_COMPILE_WIN32,
    };
    const sdk_pe_author_request_t *request = (const sdk_pe_author_request_t *)context;
    if (index == 2u) {
        return sdk_assemble_author_start(request->root, "source/toolchain/hosted/i386-windows/tool_start.asm",
                                         "manifest-author-start.o", request->startup_digest, request->checkout);
    }
    return sdk_compile_contract(request->root, sdk_author_stage, sdk_author_output, request->bundle,
                                request->digest, index == 0u ? &sdk_author_compile : &runtime);
}

static int sdk_prepare_manifest_author(const char *root, const char *bundle, const char *digest,
                                       const char *startup_digest, unsigned int workers, const char *checkout) {
    static const sdk_contract_link_t link = {
        "manifest-author", "toolchain-manifest-author.elf",
        {"contract_parse_internal.o", "ctool_host.o", "ctool.o"},
    };
    if (startup_digest != NULL) {
#define SDK_AUTHOR_IMPORT(procedure) "--import", "__imp_" #procedure "=KERNEL32.dll:" #procedure
        static const char *const imports[] = {
            SDK_AUTHOR_IMPORT(CloseHandle), SDK_AUTHOR_IMPORT(CreateFileA), SDK_AUTHOR_IMPORT(ExitProcess),
            SDK_AUTHOR_IMPORT(GetCommandLineA), SDK_AUTHOR_IMPORT(GetCurrentDirectoryA),
            SDK_AUTHOR_IMPORT(GetFileInformationByHandle), SDK_AUTHOR_IMPORT(GetLastError),
            SDK_AUTHOR_IMPORT(GetStdHandle), SDK_AUTHOR_IMPORT(ReadFile), SDK_AUTHOR_IMPORT(SetFilePointer),
            SDK_AUTHOR_IMPORT(VirtualAlloc), SDK_AUTHOR_IMPORT(VirtualFree), SDK_AUTHOR_IMPORT(WriteFile),
        };
#undef SDK_AUTHOR_IMPORT
        static const sdk_pe_object_t objects[] = {
            {sdk_author_output, "manifest-author-start.o"},
            {sdk_author_output, "manifest-author-contract.o"},
            {sdk_author_stage, "contract_parse_internal.o"},
            {sdk_author_output, "manifest-author-runtime-contract.o"},
        };
        const sdk_pe_author_request_t request = {root, bundle, digest, startup_digest, checkout};
        return cupidbuild_host_run_batch(sdk_run_pe_author_input, &request, 3u, workers) &&
               sdk_link_author_pe(root, "toolchain-manifest-author.exe", SDK_STAGE_COMPILER, 1,
                                  imports, sizeof(imports) / sizeof(imports[0]),
                                  objects, sizeof(objects) / sizeof(objects[0]));
    }
    return sdk_compile_contract(root, sdk_author_stage, sdk_author_output, bundle, digest,
                                &sdk_author_compile) &&
           sdk_link_contract(root, sdk_author_stage, sdk_author_output, &link);
}

static const sdk_contract_compile_t sdk_author_runner_compiles[] = {
    {"author-runner", "/toolchain/hosted/sdk_stage_link.cc", NULL, 900000u, SDK_COMPILE_WIN32},
    {"author-build-host", "/toolchain/cupidbuild_host.cc", NULL, 900000u, SDK_COMPILE_WIN32},
    {"author-build-core", "/toolchain/cupidbuild.cc", NULL, 900000u, SDK_COMPILE_WIN32},
    {"author-ctool-host", "/toolchain/ctool_host.cc", NULL, 900000u, SDK_COMPILE_WIN32},
    {"author-publication-runtime", "/toolchain/hosted/i386-windows/publication_runtime.cc",
     NULL, 900000u, SDK_COMPILE_WIN32},
    {"author-runner-runtime", "/toolchain/hosted/i386-windows/runtime.cc", NULL, 900000u,
     SDK_COMPILE_WIN32 | SDK_COMPILE_GNU | SDK_COMPILE_WINDOWS_UTF8_RUNTIME},
    {"author-runner-utf8", "/toolchain/hosted/i386-windows/windows_utf8.cc", NULL, 900000u,
     SDK_COMPILE_WIN32 | SDK_COMPILE_GNU | SDK_COMPILE_WINDOWS_UTF8_BUILD},
};

static const struct {
    const char *source;
    const char *object;
} sdk_author_runner_starts[] = {
    {"source/toolchain/hosted/i386-windows/utf8_tool_start.asm", "author-runner-start.o"},
    {"source/toolchain/hosted/i386-windows/utf8_publication_start.asm", "author-publication-start.o"},
    {"source/toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm", "author-build-start.o"},
    {"source/toolchain/hosted/i386-windows/final_path_start.asm", "author-final-path-start.o"},
    {"source/toolchain/hosted/i386-windows/observer_thread.asm", "author-observer-thread.o"},
};

typedef struct {
    const char *root;
    const char *bundle;
    const char *digest;
    char *const *startup_digests;
    const char *checkout;
} sdk_author_runner_request_t;

static int sdk_run_author_runner_input(const void *context, size_t index) {
    const sdk_author_runner_request_t *request = (const sdk_author_runner_request_t *)context;
    size_t compiles = sizeof(sdk_author_runner_compiles) / sizeof(sdk_author_runner_compiles[0]);
    if (index < compiles) {
        return sdk_compile_contract(request->root, sdk_author_stage, sdk_author_output,
                                    request->bundle, request->digest, &sdk_author_runner_compiles[index]);
    }
    index -= compiles;
    return sdk_assemble_author_start(request->root, sdk_author_runner_starts[index].source,
                                     sdk_author_runner_starts[index].object, request->startup_digests[index],
                                     request->checkout);
}

static int sdk_prepare_author_runner(const sdk_author_runner_request_t *request, unsigned int workers) {
#define SDK_BUILD_IMPORT(procedure) "--import", "__imp_" #procedure "=KERNEL32.dll:" #procedure
#define SDK_BUILD_NT_IMPORT(procedure) "--import", "__imp_" #procedure "=NTDLL.dll:" #procedure
    static const char *const imports[] = {
        SDK_BUILD_IMPORT(CloseHandle), SDK_BUILD_IMPORT(CreateDirectoryW), SDK_BUILD_IMPORT(CreateFileW),
        SDK_BUILD_IMPORT(CreateProcessW), SDK_BUILD_IMPORT(CreateThread), SDK_BUILD_IMPORT(DeleteFileW),
        SDK_BUILD_IMPORT(DeleteProcThreadAttributeList), SDK_BUILD_IMPORT(ExitProcess),
        SDK_BUILD_IMPORT(FindClose), SDK_BUILD_IMPORT(FindFirstFileW), SDK_BUILD_IMPORT(FindNextFileW),
        SDK_BUILD_IMPORT(FlushFileBuffers), SDK_BUILD_IMPORT(GetCommandLineW),
        SDK_BUILD_IMPORT(GetCurrentDirectoryW), SDK_BUILD_IMPORT(GetCurrentProcessId),
        SDK_BUILD_IMPORT(GetExitCodeProcess), SDK_BUILD_IMPORT(GetFileAttributesW),
        SDK_BUILD_IMPORT(GetFileInformationByHandle), SDK_BUILD_IMPORT(GetFinalPathNameByHandleW),
        SDK_BUILD_IMPORT(GetFullPathNameW),
        SDK_BUILD_IMPORT(GetLastError), SDK_BUILD_IMPORT(GetStdHandle),
        SDK_BUILD_IMPORT(InitializeProcThreadAttributeList), SDK_BUILD_IMPORT(MoveFileExW),
        SDK_BUILD_IMPORT(OpenProcess), SDK_BUILD_IMPORT(ReadFile), SDK_BUILD_IMPORT(RemoveDirectoryW),
        SDK_BUILD_IMPORT(SetFilePointer), SDK_BUILD_IMPORT(SetHandleInformation), SDK_BUILD_IMPORT(SetLastError),
        SDK_BUILD_IMPORT(TerminateProcess), SDK_BUILD_IMPORT(UpdateProcThreadAttribute),
        SDK_BUILD_IMPORT(VirtualAlloc), SDK_BUILD_IMPORT(VirtualFree),
        SDK_BUILD_IMPORT(WaitForSingleObject), SDK_BUILD_IMPORT(WriteFile),
        SDK_BUILD_NT_IMPORT(NtCreateFile), SDK_BUILD_NT_IMPORT(NtQueryDirectoryFile),
        SDK_BUILD_NT_IMPORT(NtSetInformationFile),
    };
#undef SDK_BUILD_NT_IMPORT
#undef SDK_BUILD_IMPORT
    static const sdk_pe_object_t objects[] = {
        {sdk_author_output, "author-runner-start.o"},
        {sdk_author_output, "author-publication-start.o"},
        {sdk_author_output, "author-build-start.o"},
        {sdk_author_output, "author-final-path-start.o"},
        {sdk_author_output, "author-observer-thread.o"},
        {sdk_author_output, "author-runner-contract.o"},
        {sdk_author_output, "author-build-core-contract.o"},
        {sdk_author_output, "author-build-host-contract.o"},
        {sdk_author_output, "author-ctool-host-contract.o"},
        {sdk_author_output, "author-publication-runtime-contract.o"},
        {sdk_author_stage, "ctool.o"},
        {sdk_author_stage, "elf32.o"},
        {sdk_author_stage, "seed_manifest.o"},
        {sdk_author_stage, "seed_release.o"},
        {sdk_author_stage, "contract_parse_internal.o"},
        {sdk_author_stage, "cupidbuild_artifacts.o"},
        {sdk_author_stage, "artifact_size_policy.o"},
        {sdk_author_stage, "user_syscall_abi.o"},
        {sdk_author_stage, "cupidbuild_user_abi.o"},
        {sdk_author_stage, "iso_fixture_bundle.o"},
        {sdk_author_stage, "cupidbuild_iso.o"},
        {sdk_author_stage, "cupidbuild_iso_capture.o"},
        {sdk_author_stage, "cupidbuild_iso_image.o"},
        {sdk_author_stage, "cupidbuild_iso_publication.o"},
        {sdk_author_stage, "fat16_stage.o"},
        {sdk_author_stage, "fat16_names.o"},
        {sdk_author_stage, "disk_image.o"},
        {sdk_author_stage, "cupidbuild_source_path.o"},
        {sdk_author_stage, "cupidbuild_source_file.o"},
        {sdk_author_stage, "cupidbuild_source_stage.o"},
        {sdk_author_stage, "cupidbuild_disk_integer.o"},
        {sdk_author_stage, "cupidbuild_disk_options.o"},
        {sdk_author_stage, "cupidbuild_disk_input_discovery.o"},
        {sdk_author_stage, "path_encoding.o"},
        {sdk_author_output, "author-runner-runtime-contract.o"},
        {sdk_author_output, "author-runner-utf8-contract.o"},
    };
    size_t jobs = sizeof(sdk_author_runner_compiles) / sizeof(sdk_author_runner_compiles[0]) +
                  sizeof(sdk_author_runner_starts) / sizeof(sdk_author_runner_starts[0]);
    /* Use the checked wide-path CupidBuild profile with observer workers. */
    return cupidbuild_host_run_batch(sdk_run_author_runner_input, request, jobs, workers) &&
           sdk_link_author_pe(request->root, "sdk-author-runner.exe", SDK_STAGE_BUILD, 10,
                              imports, sizeof(imports) / sizeof(imports[0]),
                              objects, sizeof(objects) / sizeof(objects[0]));
}

typedef struct {
    const char *root;
    const char *stage;
    const char *contracts;
    const char *bundle;
    const char *digest;
} sdk_stage_request_t;

typedef struct {
    const sdk_contract_compile_t *compile;
    const sdk_contract_link_t *link;
} sdk_stage_task_t;

typedef struct {
    const sdk_stage_request_t *request;
    const sdk_stage_task_t *tasks;
} sdk_contract_batch_t;

static int sdk_run_contract_task(const void *context, size_t index) {
    const sdk_contract_batch_t *batch = (const sdk_contract_batch_t *)context;
    const sdk_stage_request_t *request = batch->request;
    const sdk_stage_task_t *task = &batch->tasks[index];
    if (task->compile != NULL) {
        return sdk_compile_contract(request->root, request->stage, request->contracts,
                                    request->bundle, request->digest, task->compile);
    }
    return sdk_link_contract(request->root, request->stage, request->contracts, task->link);
}

static int sdk_stage_parallel(const sdk_stage_request_t *request, const sdk_stage_task_t *tasks,
                              size_t count, unsigned int workers) {
    const sdk_contract_batch_t batch = {request, tasks};
    return cupidbuild_host_run_batch(sdk_run_contract_task, &batch, count, workers);
}

static int sdk_build_stage(const sdk_stage_request_t *request, unsigned int workers) {
    sdk_stage_task_t tasks[sizeof(sdk_contract_compiles) / sizeof(sdk_contract_compiles[0])];
    sdk_stage_task_t shared = {sdk_find_compile("as_elf"), NULL};
    sdk_stage_task_t exclusive = {sdk_find_compile("cupidc-object"), NULL};
    sdk_stage_task_t runtime = {sdk_find_compile("runtime"), NULL};
    size_t index;
    size_t count = 0u;
    if (shared.compile == NULL || exclusive.compile == NULL || runtime.compile == NULL) {
        fprintf(stderr, "SDK stage: required compile role is missing\n");
        return 0;
    }
    for (index = 0u; index < sizeof(sdk_contract_compiles) / sizeof(sdk_contract_compiles[0]); index++) {
        const sdk_contract_compile_t *compile = &sdk_contract_compiles[index];
        if (compile != shared.compile && compile != exclusive.compile && compile != runtime.compile) {
            tasks[count].compile = compile;
            tasks[count].link = NULL;
            count++;
        }
    }
    /* The object contract needs its full memory budget after ordinary compiles drain. */
    if (!sdk_stage_parallel(request, &shared, 1u, 1u) ||
        !sdk_stage_parallel(request, tasks, count, workers) ||
        !sdk_stage_parallel(request, &exclusive, 1u, 1u) ||
        !sdk_stage_parallel(request, &runtime, 1u, 1u)) {
        return 0;
    }
    for (index = 0u; index < sizeof(sdk_contract_links) / sizeof(sdk_contract_links[0]); index++) {
        tasks[index].compile = NULL;
        tasks[index].link = &sdk_contract_links[index];
    }
    return sdk_stage_parallel(request, tasks, index, workers);
}

static int sdk_build_cohort(const char *root, const char *request_digest,
                            unsigned int workers, const char *checkout) {
    char digest[65];
    const sdk_stage_request_t stages[] = {
        {root, "bootstrap/stage-three", "source/contract-stage-three", sdk_source_bundle, digest},
        {root, "bootstrap/stage-four", "source/contract-stage-four", sdk_source_bundle, digest},
    };
    unsigned char bundle_digest[32];
    unsigned char runtime_digest[32];
    size_t index;
    if (!sdk_make_source_bundle(root, request_digest, checkout, bundle_digest)) {
        return 0;
    }
    sdk_encode_digest(bundle_digest, digest);
    for (index = 0u; index < sizeof(stages) / sizeof(stages[0]); index++) {
        if (!sdk_build_stage(&stages[index], workers)) {
            fprintf(stderr, "SDK cohort: could not build %s\n", stages[index].stage);
            return 0;
        }
    }
    return sdk_check_runtime(root, stages[1].contracts, NULL, runtime_digest) &&
           sdk_stage_publication(root) &&
           sdk_print_digest(bundle_digest) && sdk_print_digest(runtime_digest);
}

static unsigned int sdk_worker_count(const char *argument) {
    unsigned int count = (unsigned int)(argument[0] - '0');
    return count >= 1u && count <= CUPIDBUILD_HOST_BATCH_MAX_WORKERS && argument[1] == '\0' ? count : 0u;
}

#endif

int main(int argc, char **argv) {
    const sdk_contract_link_t *plan;
#if defined(CUPID_SDK_STAGE_I386)
    if (argc == 7 && strcmp(argv[1], "generation") == 0) {
        return cupidbuild_build_sdk_generation(argv[2], argv[3], argv[4], argv[5], argv[6]) ? 0 : 1;
    }
    if (argc >= 2 && strcmp(argv[1], "prepare-author") == 0) {
        int link_elf = argc == 6 && strcmp(argv[5], "elf32") == 0;
        int link_pe = (argc == 8 || argc == 9) && strcmp(argv[5], "pe32") == 0;
        unsigned int workers = link_pe ? sdk_worker_count(argv[7]) : 1u;
        if ((!link_elf && !link_pe) || !sdk_relative_path_valid(argv[3]) || workers == 0u) {
            fprintf(stderr, "SDK manifest author: invalid bundle path, target or worker count\n");
            return 2;
        }
        return sdk_prepare_manifest_author(argv[2], argv[3], argv[4], link_pe ? argv[6] : NULL,
                                            workers, link_pe ? argv[8] : NULL) ? 0 : 1;
    }
    if ((argc == 11 || argc == 12) && strcmp(argv[1], "prepare-author-runner") == 0) {
        const sdk_author_runner_request_t request = {argv[2], argv[3], argv[4], argv + 5, argv[11]};
        unsigned int workers = sdk_worker_count(argv[10]);
        if (!sdk_relative_path_valid(request.bundle) || workers == 0u) {
            fprintf(stderr, "SDK author runner: invalid bundle path or worker count\n");
            return 2;
        }
        return sdk_prepare_author_runner(&request, workers) ? 0 : 1;
    }
    if ((argc == 5 || argc == 6) && strcmp(argv[1], "build-cohort") == 0) {
        unsigned int workers = sdk_worker_count(argv[4]);
        if (workers == 0u) {
            fprintf(stderr, "SDK cohort: invalid worker count\n");
            return 2;
        }
        return sdk_build_cohort(argv[2], argv[3], workers, argv[5]) ? 0 : 1;
    }
    if (argc == 8 && strcmp(argv[1], "build") == 0) {
        sdk_stage_request_t request = {argv[2], argv[3], argv[4], argv[5], argv[6]};
        unsigned int workers = sdk_worker_count(argv[7]);
        if (!sdk_relative_path_valid(request.stage) || !sdk_relative_path_valid(request.contracts) ||
            !sdk_relative_path_valid(request.bundle) || workers == 0u) {
            fprintf(stderr, "SDK stage: invalid relative path or worker count\n");
            return 2;
        }
        return sdk_build_stage(&request, workers) ? 0 : 1;
    }
#endif
    if ((argc == 4 || argc == 5) && strcmp(argv[1], "bundle") == 0) {
        unsigned char digest[32];
        return sdk_make_source_bundle(argv[2], argv[3], argv[4], digest) && sdk_print_digest(digest) ? 0 : 1;
    }
    if ((argc == 4 || argc == 5) && strcmp(argv[1], "stage-author-request") == 0) {
        return sdk_make_author_request(argv[2], argv[3], argv[4]) ? 0 : 1;
    }
    if (argc == 3 && strcmp(argv[1], "stage-publication") == 0) {
        return sdk_stage_publication(argv[2]) ? 0 : 1;
    }
    if (argc == 3 && strcmp(argv[1], "run-author") == 0) {
        return sdk_run_author(argv[2]) ? 0 : 1;
    }
    if (argc == 5 && strcmp(argv[1], "runtime") == 0) {
        if (!sdk_relative_path_valid(argv[3])) {
            fprintf(stderr, "SDK runtime check: invalid relative stage directory\n");
            return 2;
        }
#if defined(_WIN32)
        fprintf(stderr, "SDK runtime check requires the Linux i386 worker\n");
        return 2;
#else
        return sdk_check_runtime(argv[2], argv[3], argv[4], NULL) ? 0 : 1;
#endif
    }
    if (argc == 8 && strcmp(argv[1], "compile") == 0) {
        const sdk_contract_compile_t *compile = sdk_find_compile(argv[7]);
        if (compile == NULL || !sdk_relative_path_valid(argv[3]) ||
            !sdk_relative_path_valid(argv[4]) || !sdk_relative_path_valid(argv[5])) {
            fprintf(stderr, "SDK contract compile: invalid role or relative path\n");
            return 2;
        }
        return sdk_compile_contract(argv[2], argv[3], argv[4], argv[5], argv[6], compile) ? 0 : 1;
    }
    if (argc != 5) {
#if defined(CUPID_SDK_STAGE_I386)
        fprintf(stderr, "usage: sdk-stage-link build-cohort ROOT REQUEST-SHA256 WORKERS [CHECKOUT]\n"
                        "       sdk-stage-link build ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY BUNDLE SHA256 WORKERS\n"
                        "       sdk-stage-link prepare-author ROOT BUNDLE SHA256 elf32\n"
                        "       sdk-stage-link prepare-author ROOT BUNDLE SHA256 pe32 STARTUP-SHA256 WORKERS [CHECKOUT]\n"
                        "       sdk-stage-link prepare-author-runner ROOT BUNDLE SHA256 "
                        "TOOL-START-SHA256 PUBLICATION-START-SHA256 BUILD-START-SHA256 "
                        "FINAL-PATH-SHA256 OBSERVER-THREAD-SHA256 WORKERS [CHECKOUT]\n");
#endif
        fprintf(stderr, "usage: sdk-stage-link ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY ROLE\n"
                        "       sdk-stage-link compile ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY BUNDLE SHA256 ROLE\n"
                        "       sdk-stage-link bundle ROOT SHA256 [CHECKOUT]\n"
                        "       sdk-stage-link stage-author-request ROOT SHA256 [CHECKOUT]\n"
                        "       sdk-stage-link stage-publication ROOT\n"
                        "       sdk-stage-link run-author ROOT\n"
                        "       sdk-stage-link runtime ROOT CONTRACT-DIRECTORY SHA256\n");
        return 2;
    }
    if (!sdk_relative_path_valid(argv[2]) || !sdk_relative_path_valid(argv[3])) {
        fprintf(stderr, "SDK contract link: invalid relative stage directory\n");
        return 2;
    }
    plan = sdk_find_link(argv[4]);
    if (plan == NULL) {
        fprintf(stderr, "SDK contract link: unknown role %s\n", argv[4]);
        return 2;
    }
    return sdk_link_contract(argv[1], argv[2], argv[3], plan) ? 0 : 1;
}
