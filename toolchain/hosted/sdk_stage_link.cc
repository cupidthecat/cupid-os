/* Private worker for the hosted SDK tool and contract stages. */
#include "contract_parse_internal.h"
#include "cupidbuild.h"
#include "cupidbuild_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SDK_PATH_BYTES 8192u
#define SDK_IMAGE_BYTES 67108864u
#define SDK_LINK_TIMEOUT 360000u
#define SDK_LINK_DEPENDENCIES 11u
#define SDK_BUNDLE_INPUTS 512u
#define SDK_BUNDLE_PATH_BYTES 4094u
#define SDK_BUNDLE_HEADER_BYTES 12u
/* Request rows hold a length-prefixed path, a size, and a length-prefixed SHA-256. */
#define SDK_BUNDLE_REQUEST_BYTES \
    (SDK_BUNDLE_HEADER_BYTES + SDK_BUNDLE_INPUTS * (SDK_BUNDLE_PATH_BYTES + 44u))

/* Tool indexes use the checked seed artifact order. */
enum {
    SDK_STAGE_OBJECT = -1,
    SDK_STAGE_COMPILER = 1,
    SDK_STAGE_LINKER = 3,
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
    {"cupidc-pp", "cupidc-pp-contract.elf", {"cupidc_pp.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-type", "cupidc-type-contract.elf", {"cupidc_type.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-frontend", "cupidc-frontend-contract.elf",
     {"cupidc_frontend.o", "cupidc_type.o", "cupidc_pp.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-ir", "cupidc-ir-contract.elf",
     {"cupidc_ir.o", "cupidc_frontend.o", "cupidc_type.o", "cupidc_pp.o", "ctool_host.o", "ctool.o"}},
    {"cupidc-object", "cupidc-object-contract.elf",
     {"cupidc_emit.o", "cupidc_ir.o", "cupidc_frontend.o", "cupidc_type.o", "cupidc_pp.o",
      "cupidasm.o", "cupidld.o", "x86.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"elf32", "elf32-contract.elf", {"elf32.o", "ctool_host.o", "ctool.o"}},
    {"x86", "x86-contract.elf", {"x86.o", "ctool_host.o", "ctool.o"}},
    {"cupiddis", "cupiddis-contract.elf", {"cupiddis.o", "x86.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm", "cupidasm-contract.elf", {"cupidasm.o", "x86.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm-demos", "cupidasm-demos-contract.elf",
     {"cupidasm.o", "x86.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidasm-kernel-elf", "cupidasm-kernel-elf-contract.elf",
     {"as_elf.o", "cupidld.o", "cupidasm.o", "x86.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidobj", "cupidobj-contract.elf", {"cupidobj.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"cupidld", "cupidld-contract.elf", {"cupidld.o", "elf32.o", "ctool_host.o", "ctool.o"}},
    {"runtime", "cupidc-runtime-contract.elf", {NULL}},
};

typedef struct {
    const char *role;
    const char *source;
    const char *extra_include;
    unsigned int timeout;
    int gnu_extensions;
} sdk_contract_compile_t;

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
    {"runtime", "/toolchain/tests/hosted_i386_runtime_contract.cc", NULL, 360000u, 1},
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

static int sdk_snapshot_matches_digest(const cupidbuild_host_snapshot_t *snapshot,
                                       const char *digest) {
    const char *hex = "0123456789abcdef";
    size_t index;
    if (strlen(digest) != sizeof(snapshot->sha256) * 2u) {
        return 0;
    }
    for (index = 0u; index < sizeof(snapshot->sha256); index++) {
        if (digest[index * 2u] != hex[snapshot->sha256[index] >> 4u] ||
            digest[index * 2u + 1u] != hex[snapshot->sha256[index] & 15u]) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    cupidbuild_host_transaction_t *transaction;
    uint64_t offset;
} sdk_bundle_writer_t;

static void sdk_bundle_put_u32(unsigned char *bytes, uint32_t value) {
    bytes[0] = (unsigned char)value;
    bytes[1] = (unsigned char)(value >> 8u);
    bytes[2] = (unsigned char)(value >> 16u);
    bytes[3] = (unsigned char)(value >> 24u);
}

static int sdk_bundle_write(sdk_bundle_writer_t *writer, const unsigned char *bytes, size_t size) {
    if (!cupidbuild_host_candidate_store_write(writer->transaction, writer->offset, bytes, size)) {
        return 0;
    }
    writer->offset += size;
    return 1;
}

static int sdk_bundle_copy_source(void *context, uint64_t offset, const unsigned char *bytes,
                                  size_t size) {
    const sdk_bundle_writer_t *writer = (const sdk_bundle_writer_t *)context;
    return cupidbuild_host_candidate_store_write(writer->transaction, writer->offset + offset,
                                                 bytes, size);
}

static int sdk_bundle_read_row(error_context_t *error, binary_reader_t *reader, byte_slice_t *path,
                               uint32_t *size, byte_slice_t *sha256) {
    return cupid_contract_binary_read_slice(error, reader, path) &&
           cupid_contract_binary_read_u32(error, reader, size) &&
           cupid_contract_binary_read_slice(error, reader, sha256);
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
        size_t position;
        if (!sdk_bundle_read_row(error, &reader, &path, &size, &sha256)) {
            return 0;
        }
        if (sha256.size != 32u || path.size > SDK_BUNDLE_PATH_BYTES ||
            !cupid_contract_logical_path_valid(path.bytes, path.size)) {
            return cupid_contract_set_error(error, "invalid source path or digest");
        }
        for (position = 0u; position < path.size; position++) {
            unsigned char byte = path.bytes[position];
            if (byte < 32u || byte >= 127u || byte == (unsigned char)':') {
                return cupid_contract_set_error(error, "invalid source path character");
            }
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
                                      sdk_bundle_writer_t *writer, error_context_t *error) {
    unsigned char header[SDK_BUNDLE_HEADER_BYTES] = "CUPSRC1\n";
    unsigned char row[9u];
    char observed_path[sizeof("source/") + SDK_BUNDLE_PATH_BYTES] = "source/";
    uint32_t index;
    sdk_bundle_put_u32(header + 8u, count);
    if (!sdk_bundle_write(writer, header, sizeof(header))) {
        return 0;
    }
    row[8] = '/';
    for (index = 0u; index < count; index++) {
        byte_slice_t path;
        byte_slice_t sha256;
        uint32_t size;
        cupidbuild_host_stream_observation_t observed;
        char *logical = observed_path + sizeof("source/") - 1u;
        if (!sdk_bundle_read_row(error, reader, &path, &size, &sha256)) {
            return 0;
        }
        (void)memcpy(logical, path.bytes, path.size);
        logical[path.size] = '\0';
        sdk_bundle_put_u32(row, (uint32_t)path.size + 1u);
        sdk_bundle_put_u32(row + 4u, size);
        if (!sdk_bundle_write(writer, row, sizeof(row)) ||
            !sdk_bundle_write(writer, path.bytes, path.size)) {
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

static int sdk_make_source_bundle(const char *root, const char *request_digest) {
    char request_path[SDK_PATH_BYTES];
    char message[128] = "";
    error_context_t error = {message, sizeof(message), 0};
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_host_snapshot_t request;
    cupidbuild_host_snapshot_t candidate;
    sdk_bundle_writer_t writer;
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
    size_t index;
    if (!sdk_path(request_path, sizeof(request_path), root, "sdk-contracts.request") ||
        !cupidbuild_host_publication_transaction_open_bounded(root, "sdk-contracts.cupsrc",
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
        !cupidbuild_host_observer_open(root, &observer)) {
        goto done;
    }
    writer.transaction = transaction;
    writer.offset = 0u;
    ok = sdk_bundle_capture_sources(&reader, count, observer, &writer, &error) &&
         writer.offset == extent &&
         cupidbuild_host_transaction_borrow_observer(transaction, observer) &&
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
    if (!transaction_closed || !observer_closed) {
        fprintf(stderr, "SDK source bundle: cleanup failed\n");
        return 0;
    }
    if (!ok) {
        return 0;
    }
    for (index = 0u; index < sizeof(candidate.sha256); index++) {
        if (printf("%02x", (unsigned int)candidate.sha256[index]) < 0) {
            return 0;
        }
    }
    return putchar('\n') != EOF && fflush(stdout) == 0;
}

#if !defined(_WIN32)
static int sdk_check_runtime(const char *root, const char *contracts, const char *digest) {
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
    if (!sdk_snapshot_matches_digest(&tool_snapshot, digest)) {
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
    const char *arguments[16];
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
    if (plan->gnu_extensions) {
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
        const char *directory = strcmp(object, "as_elf.o") == 0 ? contracts : stage;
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

#if defined(CUPID_SDK_STAGE_I386)
#define SDK_STAGE_MAX_WORKERS 8u
#define SDK_LINUX_EXIT 1
#define SDK_LINUX_FORK 2
#define SDK_LINUX_WAITPID 7
#define SDK_LINUX_EINTR 4

int cupid_linux_syscall0(int number);
int cupid_linux_syscall1(int number, unsigned int first);
int cupid_linux_syscall3(int number, unsigned int first, unsigned int second, unsigned int third);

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

typedef int (*sdk_job_t)(const void *context, size_t index);

static int sdk_run_batch(sdk_job_t run, const void *context, size_t count, unsigned int workers) {
    size_t next = 0u;
    size_t running = 0u;
    int ok = 1;
    while ((ok && next < count) || running > 0u) {
        while (ok && next < count && running < workers) {
            int child = cupid_linux_syscall0(SDK_LINUX_FORK);
            if (child == 0) {
                int success = run(context, next);
                if (fflush(stderr) != 0) {
                    success = 0;
                }
                (void)cupid_linux_syscall1(SDK_LINUX_EXIT, success ? 0u : 1u);
                return 0;
            }
            if (child < 0) {
                fprintf(stderr, "SDK stage: cannot start worker\n");
                ok = 0;
                break;
            }
            next++;
            running++;
        }
        if (running != 0u) {
            int child, status = 0;
            do {
                child = cupid_linux_syscall3(SDK_LINUX_WAITPID, (unsigned int)-1,
                                              (unsigned int)&status, 0u);
            } while (child == -SDK_LINUX_EINTR);
            if (child <= 0) {
                fprintf(stderr, "SDK stage: cannot collect worker status\n");
                return 0;
            }
            running--;
            if (status != 0) {
                if ((status & 0x7f) != 0) {
                    fprintf(stderr, "SDK stage: worker terminated by signal %d\n", status & 0x7f);
                }
                ok = 0;
            }
        }
    }
    return ok;
}

static int sdk_stage_parallel(const sdk_stage_request_t *request, const sdk_stage_task_t *tasks,
                              size_t count, unsigned int workers) {
    const sdk_contract_batch_t batch = {request, tasks};
    return sdk_run_batch(sdk_run_contract_task, &batch, count, workers);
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

#define SDK_GENERATION_PHASES 5u
#define SDK_GENERATION_JOBS 128u
#define SDK_GENERATION_INPUTS 64u
#define SDK_GENERATION_REQUEST_BYTES 65536u
#define SDK_GENERATION_NAME_BYTES 64u
#define SDK_GENERATION_OUTPUT_BYTES 96u

enum { GENERATION_C, GENERATION_ASM, GENERATION_LINK, GENERATION_DIS };

static const char *const sdk_generation_tools[] = {
    "cupidc.elf", "cupidasm.elf", "cupidld.elf", "cupiddis.elf",
};
static const unsigned int sdk_generation_deadlines[] = {360000u, 120000u, 180000u, 120000u};
static const unsigned int sdk_generation_phases[] = {
    GENERATION_C, GENERATION_ASM, GENERATION_LINK, GENERATION_C, GENERATION_LINK,
};
static const char *const sdk_generation_peers[] = {
    "cupidasm.elf", "cupiddis.elf", "cupidld.elf", "cupidobj.elf", "cupidbuild.elf",
};

typedef struct {
    const char *output;
    const char *inputs[SDK_GENERATION_INPUTS];
    uint32_t input_count;
    uint32_t gnu;
} sdk_generation_job_t;

typedef struct {
    const char *root;
    const char *producers;
    const char *stage;
    const unsigned char *producer_digests;
    sdk_generation_job_t jobs[SDK_GENERATION_JOBS];
    uint32_t phase_counts[SDK_GENERATION_PHASES];
    uint32_t workers;
} sdk_generation_t;

static const char *sdk_generation_string(error_context_t *error, binary_reader_t *reader,
                                          size_t limit) {
    byte_slice_t slice;
    if (!cupid_contract_binary_read_slice(error, reader, &slice) || slice.size < 2u ||
        slice.size > limit || slice.bytes[slice.size - 1u] != 0u ||
        memchr(slice.bytes, 0, slice.size - 1u) != NULL) {
        return NULL;
    }
    return (const char *)slice.bytes;
}

static int sdk_generation_has_suffix(const char *text, const char *suffix) {
    const size_t size = strlen(text);
    const size_t suffix_size = strlen(suffix);
    return size > suffix_size && strcmp(text + size - suffix_size, suffix) == 0;
}

static int sdk_generation_read_job(error_context_t *error, binary_reader_t *reader,
                                   sdk_generation_t *request, size_t phase,
                                   size_t phase_start, size_t index) {
    sdk_generation_job_t *job = &request->jobs[index];
    const unsigned int kind = sdk_generation_phases[phase];
    size_t input_index;
    size_t prior;
    job->output = sdk_generation_string(error, reader, SDK_GENERATION_NAME_BYTES);
    if (job->output == NULL || strchr(job->output, '/') != NULL ||
        !sdk_relative_path_valid(job->output) ||
        !cupid_contract_binary_read_u32(error, reader, &job->gnu) ||
        !cupid_contract_binary_read_u32(error, reader, &job->input_count) ||
        job->input_count == 0u || job->input_count > SDK_GENERATION_INPUTS) {
        return 0;
    }
    for (prior = 0u; prior < index; prior++) {
        if (strcmp(job->output, request->jobs[prior].output) == 0) {
            return 0;
        }
    }
    if (kind != GENERATION_LINK) {
        job->inputs[0] = sdk_generation_string(error, reader, SDK_PATH_BYTES);
        if (job->input_count != 1u || job->inputs[0] == NULL) {
            return 0;
        }
        if (kind == GENERATION_ASM) {
            return job->gnu == 0u && strcmp(job->output, "start.o") == 0 &&
                   strcmp(job->inputs[0], "toolchain/hosted/i386-linux/start.asm") == 0;
        }
        return job->gnu <= 1u && sdk_generation_has_suffix(job->output, ".o") &&
               job->inputs[0][0] == '/' && sdk_relative_path_valid(job->inputs[0] + 1) &&
               sdk_generation_has_suffix(job->inputs[0], ".cc");
    }
    if (job->gnu != 0u || strcmp(job->output, phase == 2u ? "cupidc.elf" :
                                       sdk_generation_peers[index - phase_start]) != 0) {
        return 0;
    }
    for (input_index = 0u; input_index < job->input_count; input_index++) {
        const char *input = sdk_generation_string(error, reader, SDK_GENERATION_NAME_BYTES);
        if (input == NULL || !sdk_generation_has_suffix(input, ".o")) {
            return 0;
        }
        for (prior = 0u; prior < phase_start; prior++) {
            if (strcmp(input, request->jobs[prior].output) == 0) {
                break;
            }
        }
        if (prior == phase_start) {
            return 0;
        }
        for (prior = 0u; prior < input_index; prior++) {
            if (strcmp(input, job->inputs[prior]) == 0) {
                return 0;
            }
        }
        job->inputs[input_index] = input;
    }
    return 1;
}

static int sdk_generation_read(sdk_generation_t *request, const unsigned char *data, size_t size) {
    static const char magic[] = "CUPGEN1\n";
    const size_t header = sizeof(magic) - 1u + sizeof(sdk_generation_tools) / sizeof(char *) * 32u;
    error_context_t error = {NULL, 0u, 0};
    binary_reader_t reader = {data, size, header};
    size_t phase;
    size_t total = 0u;
    if (size < header || memcmp(data, magic, sizeof(magic) - 1u) != 0) {
        return 0;
    }
    request->producer_digests = data + sizeof(magic) - 1u;
    if (!cupid_contract_binary_read_u32(&error, &reader, &request->workers) ||
        request->workers < 1u || request->workers > SDK_STAGE_MAX_WORKERS) {
        return 0;
    }
    for (phase = 0u; phase < SDK_GENERATION_PHASES; phase++) {
        uint32_t count;
        size_t index;
        if (!cupid_contract_binary_read_u32(&error, &reader, &count) || count == 0u ||
            count > SDK_GENERATION_JOBS - total || ((phase == 1u || phase == 2u) && count != 1u) ||
            (phase == 4u && count != sizeof(sdk_generation_peers) / sizeof(char *))) {
            return 0;
        }
        request->phase_counts[phase] = count;
        for (index = total; index < total + count; index++) {
            if (!sdk_generation_read_job(&error, &reader, request, phase, total, index)) {
                return 0;
            }
        }
        total += count;
    }
    return reader.position == reader.size;
}

static int sdk_generation_run(const sdk_generation_t *request, unsigned int tool,
                              const char *const *arguments) {
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t snapshot;
    char path[SDK_PATH_BYTES];
    const char *frozen;
    int status = -1;
    int forwarded = 0;
    int ok = 0;
    if (!sdk_path(path, sizeof(path), request->producers, sdk_generation_tools[tool]) ||
        !cupidbuild_host_runner_open(request->root, &transaction) ||
        !cupidbuild_host_freeze_input(transaction, path, sdk_generation_tools[tool],
                                       &frozen, &snapshot)) {
        goto done;
    }
    if (memcmp(snapshot.sha256, request->producer_digests + tool * 32u, 32u) != 0) {
        fprintf(stderr, "SDK generation: producer digest differs for %s\n", sdk_generation_tools[tool]);
        goto done;
    }
    if (!cupidbuild_host_make_input_executable(transaction, frozen)) {
        goto done;
    }
    status = cupidbuild_host_run_captured(transaction, frozen, arguments,
                                          sdk_generation_deadlines[tool]);
    if (status >= 0) {
        forwarded = cupidbuild_host_forward_captured(transaction);
    }
    ok = status == 0 && forwarded && cupidbuild_host_require_frozen_inputs(transaction);
done:
    if (!ok) {
        fprintf(stderr, "SDK generation: %s failed (%d): %s\n", sdk_generation_tools[tool],
                status, cupidbuild_host_error(transaction));
    }
    return cupidbuild_host_transaction_close(transaction) && ok;
}

static int sdk_generation_is_object(const sdk_generation_t *request, const char *logical) {
    static const unsigned char magic[] = {0x7fu, 'E', 'L', 'F', 1u, 1u, 1u};
    unsigned char header[52];
    char path[SDK_PATH_BYTES];
    FILE *file;
    int ok;
    if (!sdk_path(path, sizeof(path), request->root, logical) || (file = fopen(path, "rb")) == NULL) {
        return 0;
    }
    ok = fread(header, 1u, sizeof(header), file) == sizeof(header) &&
         memcmp(header, magic, sizeof(magic)) == 0 && header[16] == 1u && header[17] == 0u &&
         header[18] == 3u && header[19] == 0u && header[20] == 1u &&
         header[21] == 0u && header[22] == 0u && header[23] == 0u;
    return fclose(file) == 0 && ok;
}

typedef struct {
    const sdk_generation_t *request;
    size_t first;
    unsigned int tool;
} sdk_generation_batch_t;

static int sdk_generation_job(const void *context, size_t index) {
    const sdk_generation_batch_t *batch = (const sdk_generation_batch_t *)context;
    const sdk_generation_t *request = batch->request;
    const sdk_generation_job_t *job = &request->jobs[batch->first + index];
    char output[SDK_GENERATION_OUTPUT_BYTES];
    char inputs[SDK_GENERATION_INPUTS][SDK_GENERATION_OUTPUT_BYTES];
    const char *arguments[SDK_GENERATION_INPUTS + 12u];
    const char *inspect[] = {"--require-known", "--require-local-targets",
                             "--require-code-anchors", output + 1, NULL};
    size_t count = 0u;
    size_t input;
    output[0] = '/';
    if (!sdk_path(output + 1, sizeof(output) - 1u, request->stage, job->output)) {
        return 0;
    }
    if (batch->tool == GENERATION_C) {
        arguments[count++] = "--root";
        arguments[count++] = request->root;
        arguments[count++] = "-c";
        arguments[count++] = job->inputs[0];
        arguments[count++] = "-I";
        arguments[count++] = "/toolchain";
        arguments[count++] = "--include-angle";
        arguments[count++] = "/toolchain/hosted/i386-linux/include";
        if (job->gnu) {
            arguments[count++] = "--gnu";
        }
        if (strcmp(job->output, "cupidbuild_main.o") == 0 ||
            strcmp(job->output, "cupidbuild_sdk_manifest.o") == 0) {
            arguments[count++] = "-D";
            arguments[count++] = "CUPID_TOOLCHAIN_MANIFEST_LIVE=1";
        }
        if (strcmp(job->output, "cupidbuild_sdk_manifest.o") == 0) {
            arguments[count++] = "-D";
            arguments[count++] = "CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1";
        }
        if (strcmp(job->output, "seed_manifest.o") == 0) {
            arguments[count++] = "-D";
            arguments[count++] = "CUPIDBUILD_SDK_SEED_PROFILE=1";
        }
    } else if (batch->tool == GENERATION_ASM) {
        arguments[count++] = "-f";
        arguments[count++] = "elf32";
        arguments[count++] = job->inputs[0];
    } else {
        arguments[count++] = "-m";
        arguments[count++] = "elf_i386";
        arguments[count++] = "--text-address";
        arguments[count++] = "0x08048000";
        arguments[count++] = "--entry";
        arguments[count++] = "_start";
    }
    arguments[count++] = "-o";
    arguments[count++] = batch->tool == GENERATION_C ? output : output + 1;
    if (batch->tool == GENERATION_LINK) {
        for (input = 0u; input < job->input_count; input++) {
            if (!sdk_path(inputs[input], sizeof(inputs[input]), request->stage, job->inputs[input])) {
                return 0;
            }
            arguments[count++] = inputs[input];
        }
    }
    arguments[count] = NULL;
    if (!sdk_generation_run(request, batch->tool, arguments) ||
        (batch->tool != GENERATION_LINK && (!sdk_generation_is_object(request, output + 1) ||
                                           !sdk_generation_run(request, GENERATION_DIS, inspect)))) {
        fprintf(stderr, "SDK generation: could not build %s\n", output + 1);
        return 0;
    }
    return 1;
}

static int sdk_build_generation(const char *root, const char *producers, const char *stage,
                                const char *plan, const char *digest) {
    sdk_generation_t *request = (sdk_generation_t *)calloc(1u, sizeof(*request));
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t snapshot;
    unsigned char *bytes = NULL;
    size_t size = 0u;
    size_t phase;
    size_t first = 0u;
    const char *frozen;
    char path[SDK_PATH_BYTES];
    int ok = 0;
    if (request == NULL || !sdk_relative_path_valid(stage) || strchr(stage, '/') != NULL ||
        !sdk_relative_path_valid(plan) || !sdk_path(path, sizeof(path), root, plan) ||
        !cupidbuild_host_runner_open(root, &transaction) ||
        !cupidbuild_host_freeze_input(transaction, path, "generation.plan", &frozen, &snapshot) ||
        !sdk_snapshot_matches_digest(&snapshot, digest) ||
        (bytes = cupidbuild_host_read_frozen_input(transaction, frozen,
                                                  SDK_GENERATION_REQUEST_BYTES, &size)) == NULL ||
        !sdk_generation_read(request, bytes, size)) {
        fprintf(stderr, "SDK generation: invalid frozen build request\n");
        goto done;
    }
    request->root = root;
    request->producers = producers;
    request->stage = stage;
    for (phase = 0u; phase < SDK_GENERATION_PHASES; phase++) {
        const sdk_generation_batch_t batch = {request, first, sdk_generation_phases[phase]};
        const unsigned int workers = batch.tool == GENERATION_C ? request->workers : 1u;
        if (!sdk_run_batch(sdk_generation_job, &batch, request->phase_counts[phase], workers)) {
            goto done;
        }
        first += request->phase_counts[phase];
    }
    ok = cupidbuild_host_require_frozen_inputs(transaction);
done:
    free(bytes);
    free(request);
    return cupidbuild_host_transaction_close(transaction) && ok;
}
#endif

int main(int argc, char **argv) {
    const sdk_contract_link_t *plan;
#if defined(CUPID_SDK_STAGE_I386)
    if (argc == 7 && strcmp(argv[1], "generation") == 0) {
        return sdk_build_generation(argv[2], argv[3], argv[4], argv[5], argv[6]) ? 0 : 1;
    }
    if (argc == 8 && strcmp(argv[1], "build") == 0) {
        sdk_stage_request_t request = {argv[2], argv[3], argv[4], argv[5], argv[6]};
        unsigned int workers = (unsigned int)(argv[7][0] - '0');
        if (!sdk_relative_path_valid(request.stage) || !sdk_relative_path_valid(request.contracts) ||
            !sdk_relative_path_valid(request.bundle) || workers < 1u || workers > SDK_STAGE_MAX_WORKERS ||
            argv[7][1] != '\0') {
            fprintf(stderr, "SDK stage: invalid relative path or worker count\n");
            return 2;
        }
        return sdk_build_stage(&request, workers) ? 0 : 1;
    }
#endif
    if (argc == 4 && strcmp(argv[1], "bundle") == 0) {
        return sdk_make_source_bundle(argv[2], argv[3]) ? 0 : 1;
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
        return sdk_check_runtime(argv[2], argv[3], argv[4]) ? 0 : 1;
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
        fprintf(stderr, "usage: sdk-stage-link build ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY BUNDLE SHA256 WORKERS\n");
#endif
        fprintf(stderr, "usage: sdk-stage-link ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY ROLE\n"
                        "       sdk-stage-link compile ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY BUNDLE SHA256 ROLE\n"
                        "       sdk-stage-link bundle ROOT SHA256\n"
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
