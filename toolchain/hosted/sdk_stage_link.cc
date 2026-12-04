/* Private compile and link worker for a hosted SDK contract stage. */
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

int main(int argc, char **argv) {
    const sdk_contract_link_t *plan;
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
        fprintf(stderr, "usage: sdk-stage-link ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY ROLE\n"
                        "       sdk-stage-link compile ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY BUNDLE SHA256 ROLE\n");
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
