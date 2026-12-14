/* The public SDK uses the Linux i386 ABI on both hosts. */
int cupid_linux_syscall0(int number);
static const char *const contracts[] = {
    "core", "cupidasm", "cupidasm-demos", "cupidasm-kernel-elf",
    "cupidc-frontend", "cupidc-ir", "cupidc-object", "cupidc-pp", "cupidc-type",
    "cupiddis", "cupidld", "cupidobj", "elf32", "runtime", "user-syscall-abi", "x86"
};
/* These units contribute objects to an existing contract executable. */
static const char *const support_objects[] = {
    "as_elf", "cupiddis-images", "cupiddis-raw",
    "cupidc-object-aggregates",
    "cupidc-object-attributes",
    "cupidc-object-automatic",
    "cupidc-object-bit-fields",
    "cupidc-object-bridges",
    "cupidc-object-control",
    "cupidc-object-conversions",
    "cupidc-object-declarations",
    "cupidc-object-descriptors",
    "cupidc-object-entry",
    "cupidc-object-execution",
    "cupidc-object-extended",
    "cupidc-object-file-fabs",
    "cupidc-object-file-math",
    "cupidc-object-floating-math",
    "cupidc-object-hosted",
    "cupidc-object-inline-asm",
    "cupidc-object-integer",
    "cupidc-object-literals",
    "cupidc-object-narrow",
    "cupidc-object-pointers",
    "cupidc-object-ports",
    "cupidc-object-powers",
    "cupidc-object-returns",
    "cupidc-object-scalars",
    "cupidc-object-simd",
    "cupidc-object-static-checks",
    "cupidc-object-static-data",
    "cupidc-object-support",
    "cupidc-object-transcendentals",
    "cupidc-object-transport",
    "cupidc-object-wide-calls",
    "cupidc-object-wide-ops",
    "cupidc-object-wide-values",
};
static char worker[PATH_BYTES];
static unsigned char worker_hash[32];

static void text_field(const char *s) { field(s, strlen(s)); }

static size_t selected(unsigned int flag) {
    size_t i, count = 0;
    for (i = 0; i < COUNT(inputs); i++) if (inputs[i].flags & flag) count++;
    return count;
}

static int product_run(const char *name, const char *cwd, const char *const *args) {
    char path[PATH_BYTES], dir[PATH_BYTES];
    size_t i;
    for (i = 0; i < PRODUCTS; i++) {
        if (!strcmp(product(i), name))
            return join(dir, stages, "stage-four") && join(path, dir, name) &&
                   run(cwd, path, fourth[i].digest, args);
    }
    return 0;
}

static int hash_file(const char *name, unsigned char *digest) {
    cupidbuild_host_observer_t *observer = NULL;
    cupidbuild_file_t file;
    int ok = cupidbuild_host_observer_open(workspace, &observer) && cupidbuild_capture(observer, name, &file);
    if (ok) {
        memcpy(digest, file.digest, 32);
        free(file.bytes);
        ok = cupidbuild_host_observer_require_unchanged(observer);
    }
    return cupidbuild_host_observer_close(observer) && ok;
}

static int build_worker(void) {
    static const char relative[] = "source/sdk-stage-link/sdk-stage-link.elf";
    char source[PATH_BYTES], bundle[PATH_BYTES], digest[65];
    const char *compile[] = {"--root", source, "--source-bundle", bundle,
        "-D", "CUPID_SDK_STAGE_I386=1", "-c", "/toolchain/hosted/sdk_stage_link.cc",
        "-I", "/toolchain", "--include-angle", "/toolchain/hosted/i386-linux/include",
        "-o", "/sdk-stage-link/sdk_stage_link.o", NULL};
    const char *link[80] = {"-m", "elf_i386", "--text-address", "0x08048000",
                            "--entry", "_start", "-o", worker};
    char objects[64][128], paths[64][192];
    size_t i, count = split(links[COUNT(links)-1].objects, objects, COUNT(objects));
    begin("CUPSRC1\n", 8);
    word(selected(WORKER));
    for (i = 0; i < COUNT(inputs); i++) {
        if (!(inputs[i].flags & WORKER)) continue;
        word(strlen(inputs[i].path)+1);
        word(files[i].size);
        append("/", 1);
        append(inputs[i].path, strlen(inputs[i].path));
        append(files[i].bytes, files[i].size);
    }
    if (!count || !join(worker, workspace, relative) || !join(source, workspace, "source") ||
        !join(bundle, source, "sdk-stage-link/worker.cupsrc") ||
        !finish(workspace, "source/sdk-stage-link/worker.cupsrc", digest) ||
        !product_run("cupidc.elf", source, compile)) return 0;
    for (i = 0; i < count; i++) {
        snprintf(paths[i], sizeof(paths[i]), "bootstrap/stage-four/%s", objects[i]);
        link[8+i] = !strcmp(objects[i], "cupidbuild_main.o") ?
                    "source/sdk-stage-link/sdk_stage_link.o" : paths[i];
    }
    link[8+count] = NULL;
    return product_run("cupidld.elf", workspace, link) && hash_file(relative, worker_hash);
}

static int cohort(const char *jobs) {
    char digest[65];
    const char *args[] = {"build-cohort", workspace, digest, jobs, root, NULL};
    size_t i;
    begin("CUPSRQ1\n", 8);
    word(COUNT(inputs));
    for (i = 0; i < COUNT(inputs); i++) {
        text_field(inputs[i].path);
        word(files[i].size);
        field(files[i].digest, 32);
    }
    return finish(workspace, "sdk-contracts.request", digest) &&
           parents(workspace, "source/contract-stage-three/x") &&
           parents(workspace, "source/contract-stage-four/x") &&
           parents(workspace, "publication/x") &&
           run(workspace, worker, worker_hash, args) && stable();
}

static void names(unsigned int flag) {
    size_t i;
    word(selected(flag));
    for (i = 0; i < COUNT(inputs); i++) if (inputs[i].flags & flag) text_field(inputs[i].path);
}

static void contract_name(const char *role, int executable, char *file) {
    if (!strcmp(role, "as_elf")) strcpy(file, "as_elf.o");
    else if (executable && !strcmp(role, "runtime")) strcpy(file, "cupidc-runtime-contract.elf");
    else snprintf(file, 128, "%s-contract.%s", role, executable ? "elf" : "o");
}

static void sort_names(const char **rows, size_t count);

static void contract_lane(int executable) {
    const char *roles[COUNT(contracts) + COUNT(support_objects)];
    size_t i, count = COUNT(contracts);
    char name[128];
    for (i = 0; i < count; i++) roles[i] = contracts[i];
    if (!executable) {
        for (i = 0; i < COUNT(support_objects); i++) roles[count++] = support_objects[i];
        sort_names(roles, count);
    }
    word(count);
    for (i = 0; i < count; i++) {
        text_field(roles[i]);
        contract_name(roles[i], executable, name);
        text_field(name);
    }
}

static void sort_names(const char **rows, size_t count) {
    size_t i, j;
    for (i = 1; i < count; i++) {
        const char *value = rows[i];
        for (j = i; j && strcmp(rows[j-1], value) > 0; j--) rows[j] = rows[j-1];
        rows[j] = value;
    }
}

static void artifacts(void) {
    char files_out[COUNT(contracts)+COUNT(links)][128];
    const char *sorted[COUNT(files_out)];
    size_t i;
    for (i = 0; i < COUNT(contracts); i++) contract_name(contracts[i], 1, files_out[i]);
    for (i = 0; i < COUNT(links); i++)
        snprintf(files_out[COUNT(contracts)+i], 128, "cupidc-%s", links[i].name);
    for (i = 0; i < COUNT(sorted); i++) sorted[i] = files_out[i];
    sort_names(sorted, COUNT(sorted));
    word(COUNT(sorted));
    for (i = 0; i < COUNT(sorted); i++) text_field(sorted[i]);
}

static void product_lane(size_t first, size_t count) {
    const char *sorted[PRODUCTS];
    size_t i;
    for (i = 0; i < count; i++) sorted[i] = product(first+i);
    sort_names(sorted, count);
    word(count);
    for (i = 0; i < count; i++) {
        field(sorted[i], (size_t)(strrchr(sorted[i], '.')-sorted[i]));
        text_field(sorted[i]);
    }
}

static int author_plan(char *digest) {
    char hash[65], inventory[65], file[80], dest[128];
    size_t i;
    uint32_t size;
    if (!snapshot(inventory) || !save(workspace, "manifest-author-seed/manifest.json",
                                    manifests[0].bytes, manifests[0].size)) return 0;
    begin("CUPARQ3\n", 8);
    word(0);
    append("CUPMAN5\0", 8);
    cupidbuild_hex(manifests[0].digest, hash);
    text_field(hash);
    text_field(reviewed.linux_plan_sha256);
    word(COUNT(seed_names));
    for (i = 0; i < COUNT(seed_names); i++) {
        cupidbuild_file_t *f = &seeds[0][i];
        snprintf(file, sizeof(file), "%s.elf", seed_names[i]);
        snprintf(dest, sizeof(dest), "manifest-author-seed/%s", file);
        if (!save(workspace, dest, f->bytes, f->size)) return 0;
        text_field(file);
        word(f->size);
        word(0);
        cupidbuild_hex(f->digest, hash);
        text_field(hash);
    }
    size = plan.used-12;
    memcpy(plan.data+8, &size, 4);
    artifacts();
    names(SDK);
    names(BOOT);
    text_field(inventory);
    text_field("bootstrap/seeds/i386-linux/manifest.json");
    contract_lane(0);
    contract_lane(1);
    product_lane(0, PRODUCTS-COUNT(links));
    product_lane(PRODUCTS-COUNT(links), COUNT(links));
    return finish(workspace, "sdk-author.plan", digest);
}

static int author(void) {
    unsigned char hash[32];
    char digest[65], bundle[65];
    const char *stage[] = {"stage-author-request", workspace, digest, root, NULL};
    const char *prepare[] = {"prepare-author", workspace, "sdk-contracts.cupsrc", bundle, "elf32", NULL};
    const char *execute[] = {"run-author", workspace, NULL};
    if (!hash_file("sdk-contracts.cupsrc", hash) || !author_plan(digest)) return 0;
    cupidbuild_hex(hash, bundle);
    return run(workspace, worker, worker_hash, stage) &&
           parents(workspace, "source/manifest-author-build/x") &&
           run(workspace, worker, worker_hash, prepare) &&
           run(workspace, worker, worker_hash, execute) && stable();
}

static int sdk(const char *output, const char *stage_id, const char *jobs) {
    char parent[PATH_BYTES], temp[PATH_BYTES], candidate[PATH_BYTES], backup[PATH_BYTES];
    char *leaf;
    const char *publish[] = {"publish-sdk", "--root", root, "--candidate", candidate,
        "--output", output, "--backup", backup, "--seed-release", "bootstrap/seeds/release.json",
        "--retire-backup", NULL};
    const char *verify_candidate[] = {"verify-sdk", "--root", root, "--output", candidate,
                                      "--seed-release", "bootstrap/seeds/release.json", NULL};
    char pid[16];
    const char *id = stage_id;
    size_t i;
    if (!jobs) jobs = "2";
    if (jobs[0] < '1' || jobs[0] > '8' || jobs[1]) {
        fprintf(stderr, "SDK jobs must be between 1 and 8\n");
        return 0;
    }
    if (!id) {
        snprintf(pid, sizeof(pid), "%d", cupid_linux_syscall0(20));
        id = pid;
    }
    if (!*id || strlen(id) >= sizeof(pid)) return 0;
    for (i = 0; id[i]; i++) if (id[i] < '0' || id[i] > '9') return 0;
    if (strlen(output) >= PATH_BYTES-100) return 0;
    strcpy(parent, output);
    leaf = strrchr(parent, '/');
    if (!leaf || strcmp(leaf+1, "cupidc-contracts")) return 0;
    *leaf = 0;
    snprintf(temp, sizeof(temp), "%s/.cupidc-contracts-build-%s", parent, id);
    snprintf(backup, sizeof(backup), "%s/.cupidc-contracts.backup-%s", parent, id);
    if (!join(candidate, temp, "publication") || !bootstrap(temp, 1)) return 0;
    puts("Building the SDK worker with stage four");
    if (!build_worker() || !cohort(jobs) || !author()) return 0;
    /* On a Windows volume, leave the directory rename to native CupidBuild. */
    return product_run("cupidbuild.elf", root, stage_id ? verify_candidate : publish);
}
