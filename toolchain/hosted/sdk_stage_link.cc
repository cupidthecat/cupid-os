/* Private link worker for a hosted SDK contract stage. */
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

static int sdk_freeze_link_input(cupidbuild_host_transaction_t *transaction,
                                 const char *root, const char *directory, const char *name,
                                 int tool,
                                 const char **frozen) {
    char path[SDK_PATH_BYTES];
    unsigned char *bytes;
    size_t size = 0u;
    int valid;
    int count = snprintf(path, sizeof(path), "%s/%s/%s", root, directory, name);
    if (count <= 0 || (size_t)count >= sizeof(path) ||
        !cupidbuild_host_freeze_input(transaction, path, name, frozen, NULL)) {
        fprintf(stderr, "SDK contract link: cannot freeze %s/%s\n", directory, name);
        return 0;
    }
    bytes = cupidbuild_host_read_frozen_input(transaction, *frozen, SDK_IMAGE_BYTES, &size);
    if (tool) {
#if defined(_WIN32)
        valid = cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_PE32, 3u, 1, 4);
#else
        valid = cupidbuild_validate_seed_image_bytes(bytes, size, CUPIDBUILD_SEED_ELF32, 3u, 1, 0);
#endif
        valid = valid && cupidbuild_host_make_input_executable(transaction, *frozen);
    } else {
        valid = cupidbuild_validate_compiler_object_bytes(bytes, size);
    }
    free(bytes);
    if (!valid) {
        fprintf(stderr, "SDK contract link: invalid staged input %s/%s\n", directory, name);
    }
    return valid;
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
        !sdk_freeze_link_input(transaction, root, stage, tool, 1, &linker)) {
        goto done;
    }
    arguments[8] = cupidbuild_host_candidate(transaction);
    if (!sdk_freeze_link_input(transaction, root, stage, "start.o", 0, &arguments[argument_count++]) ||
        !sdk_freeze_link_input(transaction, root, contracts, contract_object, 0, &arguments[argument_count++])) {
        goto done;
    }
    for (index = 0u; plan->dependencies[index] != NULL; index++) {
        const char *object = plan->dependencies[index];
        const char *directory = strcmp(object, "as_elf.o") == 0 ? contracts : stage;
        if (!sdk_freeze_link_input(transaction, root, directory, object, 0, &arguments[argument_count++])) {
            goto done;
        }
    }
    if (!sdk_freeze_link_input(transaction, root, stage, "runtime.o", 0, &arguments[argument_count++])) {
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
    if (argc != 5) {
        fprintf(stderr, "usage: sdk-stage-link ROOT STAGE-DIRECTORY CONTRACT-DIRECTORY ROLE\n");
        return 2;
    }
    if (!cupid_contract_logical_path_valid((const unsigned char *)argv[2], strlen(argv[2])) ||
        !cupid_contract_logical_path_valid((const unsigned char *)argv[3], strlen(argv[3]))) {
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
