/**
 * @file driver.cc
 * @brief Verify checked tools and run the host bootstrap under the Cupid i386 ABI.
 *
 * The driver freezes source inputs and compares successive tool generations.
 * Linux also builds the SDK worker. Both hosts can plan and record kernel
 * object reuse against a verified checkout.
 */
#include "cupidbuild/observed_file.h"
#include "cupidbuild/object_receipt.h"
#include "cupidbuild_host.h"
#include "seed_manifest.h"
#include "seed_release.h"
static cupid_seed_release_t reviewed;
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#define SUFFIX ".exe"
#define SEED "bootstrap/seeds/i386-windows"
#define MAGIC "CUPWIN1\n"
#else
int cupid_linux_syscall2(int number, unsigned int first, unsigned int second);
#define SUFFIX ".elf"
#define SEED "bootstrap/seeds/i386-linux"
#define MAGIC "CUPGEN1\n"
#endif

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define PATH_BYTES 4096
#define BOOT 1u
#define SDK 2u
#define WORKER 4u
typedef struct { const char *path; unsigned int flags; } input_t;
typedef struct { const char *name; const char *path; unsigned int flags; } source_t;
typedef struct { const char *name; const char *imports; const char *objects; } link_t;
#include "inputs.inc"
#include "generations.inc"

typedef struct {
    unsigned char data[1024 * 1024];
    size_t used;
    int failed;
} buffer_t;
static buffer_t plan;
static const char *root;
static char workspace[PATH_BYTES];
static char stages[PATH_BYTES];
static cupidbuild_host_observer_t *checkout;
static cupidbuild_host_observer_t *frozen_sources;
static cupidbuild_host_observer_t *stage_three;
static cupidbuild_file_t files[COUNT(inputs)];
static const char *const seed_names[] = {"cupidasm", "cupidbuild", "cupidc", "cupiddis", "cupidld", "cupidobj"};
static cupidbuild_file_t seeds[2][6];
static cupidbuild_file_t manifests[2];

static int join(char *out, const char *base, const char *name) {
    int n = snprintf(out, PATH_BYTES, "%s/%s", base, name);
    return n > 0 && n < PATH_BYTES;
}

static int parents(const char *base, const char *name) {
    cupidbuild_host_output_parent_t *p = NULL;
    int ok = cupidbuild_host_output_parent_prepare(base, name, &p);
    return cupidbuild_host_output_parent_close(p) && ok;
}

static int fresh(const char *base, const char *name, char *path) {
    if (!parents(base, name) || !join(path, base, name)) return 0;
#ifdef _WIN32
    if (CreateDirectoryA(path, NULL)) return 1;
#else
    if (cupid_linux_syscall2(39, (unsigned int)path, 0700u) == 0) return 1;
#endif
    fprintf(stderr, "CupidBuild needs a new output directory: %s\n", path);
    return 0;
}

static int save(const char *base, const char *name, const void *bytes, size_t size) {
    char path[PATH_BYTES];
    FILE *out;
    int ok;
    if (!join(path, base, name) || !parents(base, name)) return 0;
    out = fopen(path, "wb");
    if (!out) {
        fprintf(stderr, "Cannot write %s\n", path);
        return 0;
    }
    ok = fwrite(bytes, 1, size, out) == size;
    return fclose(out) == 0 && ok;
}

static int stable(void) {
    if (frozen_sources && !cupidbuild_host_observer_require_source_unchanged(frozen_sources)) {
        fprintf(stderr, "Copied sources changed: %s\n", cupidbuild_host_observer_error(frozen_sources));
        return 0;
    }
    if (stage_three && !cupidbuild_host_observer_require_unchanged(stage_three)) {
        fprintf(stderr, "Stage three changed: %s\n", cupidbuild_host_observer_error(stage_three));
        return 0;
    }
    if (cupidbuild_host_observer_require_source_unchanged(checkout)) return 1;
    fprintf(stderr, "Bootstrap inputs changed: %s\n", cupidbuild_host_observer_error(checkout));
    return 0;
}

/* Hold the files the compiler actually reads, including their directory
 * bindings. New stage outputs may appear alongside this source tree. */
static int retain_sources(void) {
    size_t i;
    if (!cupidbuild_host_observer_open_source_quota(stages, 4096, &frozen_sources)) return 0;
    for (i = 0; i < COUNT(inputs); i++) {
        cupidbuild_file_t copy;
        if (!(inputs[i].flags & BOOT)) continue;
        if (!cupidbuild_capture(frozen_sources, inputs[i].path, &copy)) return 0;
        free(copy.bytes);
        if (copy.size != files[i].size || memcmp(copy.digest, files[i].digest, 32)) {
            fprintf(stderr, "Copied source differs: %s\n", inputs[i].path);
            return 0;
        }
    }
    return 1;
}

static int verify(void) {
    static const char *const dirs[] = {"bootstrap/seeds/i386-linux", "bootstrap/seeds/i386-windows"};
    cupidbuild_file_t release;
    char error[512];
    char digest[65];
    char name[256];
    size_t target, i, j;
    if (!cupidbuild_capture(checkout, "bootstrap/seeds/release.json", &release) ||
        !cupidbuild_capture(checkout, "bootstrap/seeds/i386-linux/manifest.json", &manifests[0]) ||
        !cupidbuild_capture(checkout, "bootstrap/seeds/i386-windows/manifest.json", &manifests[1])) return 0;
    if (!cupid_seed_release_parse(release.bytes, release.size, &reviewed, error, sizeof(error)) ||
        !cupid_seed_pair_validate(release.bytes, release.size, manifests[0].bytes, manifests[0].size,
                                  manifests[1].bytes, manifests[1].size, error, sizeof(error))) {
        fprintf(stderr, "Seed pair rejected: %s\n", error);
        return 0;
    }
    for (target = 0; target < 2; target++) {
        cupid_seed_manifest_result_t result;
        cupidbuild_file_t *m = &manifests[target];
        if (!cupid_seed_manifest_validate_release(release.bytes, release.size, m->bytes, m->size,
                target+1, &result, error, sizeof(error)) || result.artifact_count != 6) return 0;
        {
            const char *members[7];
            for (i = 0; i < 6; i++) members[i] = result.artifacts[i].file;
            members[6] = "manifest.json";
            if (!cupidbuild_host_observer_directory(checkout, dirs[target], members, 7)) {
                fprintf(stderr, "Unexpected files in %s\n", dirs[target]);
                return 0;
            }
        }
        for (i = 0; i < COUNT(seed_names); i++) {
            cupidbuild_file_t *f = &seeds[target][i];
            snprintf(name, sizeof(name), "%s.%s", seed_names[i], target ? "exe" : "elf");
            for (j = 0; j < 6 && strcmp(name, result.artifacts[j].file); j++) {}
            if (j == 6) return 0;
            snprintf(name, sizeof(name), "%s/%s", dirs[target], result.artifacts[j].file);
            if (!cupidbuild_capture(checkout, name, f)) return 0;
            cupidbuild_hex(f->digest, digest);
            if (result.artifacts[j].size != f->size || strcmp(result.artifacts[j].sha256, digest)) {
                fprintf(stderr, "Seed bytes differ: %s\n", name);
                return 0;
            }
        }
    }
    free(release.bytes);
    return stable();
}

static void append(const void *data, size_t length) {
    if (length > sizeof(plan.data) - plan.used) {
        plan.failed = 1;
        return;
    }
    memcpy(plan.data + plan.used, data, length);
    plan.used += length;
}

static void word(uint32_t value) { append(&value, 4); }
static void field(const void *data, size_t length) { word(length); append(data, length); }
static void stringz(const char *name) { field(name, strlen(name)+1); }
static void begin(const char *magic, size_t length) {
    plan.used = 0;
    plan.failed = 0;
    append(magic, length);
}

static int finish(const char *base, const char *name, char *digest) {
    unsigned char hash[32];
    if (plan.failed || !save(base, name, plan.data, plan.used)) return 0;
    cupidbuild_host_sha256_bytes(plan.data, plan.used, hash);
    cupidbuild_hex(hash, digest);
    return 1;
}

static int run(const char *cwd, const char *path, const unsigned char *expected,
               const char *const *args) {
    cupidbuild_host_transaction_t *tx = NULL;
    cupidbuild_host_snapshot_t snapshot;
    const char *tool;
    int status = -1, ok = 0;
    if (cupidbuild_host_runner_open(cwd, &tx) &&
        cupidbuild_host_freeze_input(tx, path, "producer" SUFFIX, &tool, &snapshot) &&
        !memcmp(snapshot.sha256, expected, 32) && cupidbuild_host_make_input_executable(tx, tool)) {
        status = cupidbuild_host_run_captured(tx, tool, args, 12600000u);
        ok = cupidbuild_host_forward_captured(tx) && status == 0 &&
             cupidbuild_host_require_frozen_inputs(tx);
    }
    if (!ok) fprintf(stderr, "Failed %s %s (%d): %s\n", path, args[0], status, cupidbuild_host_error(tx));
    return cupidbuild_host_transaction_close(tx) && ok;
}

static void compile_jobs(const source_t *jobs, size_t count) {
    size_t i;
    word(count);
    for (i = 0; i < count; i++) {
        stringz(jobs[i].name);
        word(jobs[i].flags);
        word(1);
        stringz(jobs[i].path);
    }
}

static size_t split(const char *list, char tokens[][128], size_t capacity) {
    size_t count = 0;
    while (*list) {
        const char *end = strchr(list, ' ');
        size_t length = end ? (size_t)(end-list) : strlen(list);
        if (!length || length >= 128 || count >= capacity) return 0;
        memcpy(tokens[count], list, length);
        tokens[count++][length] = 0;
        if (!end) break;
        list = end+1;
    }
    return count;
}

static int link_jobs(const link_t *jobs, size_t count) {
    char names[64][128];
    size_t i, j, n;
    word(count);
    for (i = 0; i < count; i++) {
        stringz(jobs[i].name);
        word(0);
        n = split(jobs[i].objects, names, COUNT(names));
        if (!n) return 0;
        word(n);
        for (j = 0; j < n; j++) stringz(names[j]);
        if (!jobs[i].imports) continue;
        n = split(jobs[i].imports, names, COUNT(names));
        if (!n) return 0;
        word(n);
        for (j = 0; j < n; j++) {
            char *proc = strchr(names[j], ':');
            if (!proc) return 0;
            *proc++ = 0;
            stringz(names[j]);
            stringz(proc);
        }
    }
    return 1;
}

/* Source discovery is closed over the directories with wildcard inputs.
 * Reject a new header until it has a declared role in the shared SDK profile. */
static int headers(const char *directory, int tests) {
    cupidbuild_host_observer_t *observer = NULL;
    const cupidbuild_host_directory_snapshot_t *snapshot;
    const char *const *members;
    size_t count, i, j;
    int ok = 0;
    if (!cupidbuild_host_observer_open(root, &observer) ||
        !cupidbuild_host_observer_directory_snapshot(observer, directory, &snapshot) ||
        !cupidbuild_host_observer_directory_snapshot_names(observer, snapshot, &members, &count)) goto done;
    for (i = 0; i < count; i++) {
        const char *ext = strrchr(members[i], '.');
        char path[PATH_BYTES];
        if (!ext || (strcmp(ext, ".h") && (!tests || strcmp(ext, ".inc")))) continue;
        if (!join(path, directory, members[i])) goto done;
        for (j = 0; j < COUNT(inputs) && strcmp(inputs[j].path, path); j++) {}
        if (j == COUNT(inputs)) {
            fprintf(stderr, "Undeclared bootstrap input: %s\n", path);
            goto done;
        }
    }
    ok = cupidbuild_host_observer_require_unchanged(observer);
done:
    return cupidbuild_host_observer_close(observer) && ok;
}

static int inventory(int sdk) {
    return headers("toolchain", 0) && headers("toolchain/hosted/i386-linux/include", 0) &&
           (!sdk || (headers("toolchain/tests", 1) && headers("toolchain/tests/cupiddis", 1) &&
                     headers("toolchain/tests/cupidc_object", 1)));
}
/* The author hashes canonical, path-sorted JSON with no whitespace. */
static int snapshot(char *digest) {
    char line[512], hash[65];
    unsigned char bytes[32];
    size_t i;
    begin("{", 1);
    for (i = 0; i < COUNT(inputs); i++) {
        int n;
        if (!(inputs[i].flags & BOOT)) continue;
        cupidbuild_hex(files[i].digest, hash);
        n = snprintf(line, sizeof(line), "%s\"%s\":{\"sha256\":\"%s\",\"size\":%u}",
                     plan.used == 1 ? "" : ",", inputs[i].path, hash, files[i].size);
        if (n < 0 || (size_t)n >= sizeof(line)) return 0;
        append(line, n);
    }
    append("}", 1);
    cupidbuild_host_sha256_bytes(plan.data, plan.used, bytes);
    cupidbuild_hex(bytes, digest);
    return !plan.failed;
}


#define PRODUCTS (COUNT(compiler)+COUNT(assembly)+COUNT(peers)+COUNT(links))
static const char *product(size_t i) {
    if (i < COUNT(compiler)) return compiler[i].name;
    i -= COUNT(compiler);
    if (i < COUNT(assembly)) return assembly[i].name;
    i -= COUNT(assembly);
    if (i < COUNT(peers)) return peers[i].name;
    return links[i-COUNT(peers)].name;
}

/* Each stage still consumes only the preceding stage. The request caps
 * concurrent C compilations within its compiler and peer phases. */
#ifdef _WIN32
/* The checked Windows job digest includes the two-worker count. */
static unsigned int generation_workers = 2u;
#else
static unsigned int generation_workers = CUPIDBUILD_HOST_BATCH_MAX_WORKERS;
#endif

static int generation(const char *previous, const char *stage, const char *request,
                      const unsigned char *hashes, int first) {
    char path[PATH_BYTES], digest[65];
    const char *args[] = {"sdk-generation", stages, previous, stage, request, digest, NULL};
    if (!fresh(stages, stage, path)) return 0;
    begin(MAGIC, 8);
    append(hashes, 4*32);
    word(generation_workers);
    compile_jobs(compiler, COUNT(compiler));
    compile_jobs(assembly, COUNT(assembly));
    if (!link_jobs(links, 1)) return 0;
    compile_jobs(peers, COUNT(peers));
    if (!link_jobs(links+1, COUNT(links)-1) || !finish(stages, request, digest) ||
        !join(path, previous, "cupidbuild" SUFFIX)) return 0;
    printf("CupidBuild %s\n", stage);
#ifdef _WIN32
    /* The released worker pins its job table. Use the seed-built
     * checkout worker for stage two with the released producer tools. */
    if (first) {
        const char *publisher = "build/host-i386-windows/cupidbuild.exe";
        cupidbuild_file_t worker;
        if (!join(path, root, publisher) || !cupidbuild_capture(checkout, publisher, &worker))
            return 0;
        free(worker.bytes);
        return stable() && run(stages, path, worker.digest, args) && stable();
    }
#else
    (void)first;
#endif
    return run(stages, path, hashes + 4*32, args) && stable();
}

static const char *const producers[] = {"cupidc" SUFFIX, "cupidasm" SUFFIX, "cupidld" SUFFIX,
                                       "cupiddis" SUFFIX, "cupidbuild" SUFFIX};
static cupidbuild_file_t third[PRODUCTS];
static cupidbuild_file_t fourth[PRODUCTS];

static int observe_stage(const char *directory, cupidbuild_file_t *products, unsigned char *hashes, int compare) {
    cupidbuild_host_observer_t *observer = NULL;
    size_t i, j;
    int ok = 0;
    const char *members[PRODUCTS];
    for (i = 0; i < PRODUCTS; i++) members[i] = product(i);
    if (!cupidbuild_host_observer_open(directory, &observer) ||
        !cupidbuild_host_observer_directory(observer, "", members, PRODUCTS)) {
        fprintf(stderr, "Stage file inventory differs: %s\n", directory);
        goto done;
    }
    for (i = 0; i < PRODUCTS; i++) {
        cupidbuild_file_t *f = products + i;
        if (!cupidbuild_capture(observer, product(i), f) || !f->size) goto done;
        if (compare && (f->size != third[i].size || memcmp(f->bytes, third[i].bytes, f->size))) {
            fprintf(stderr, "Stage three and four differ: %s\n", product(i));
            goto done;
        }
        for (j = 0; j < COUNT(producers); j++)
            if (!strcmp(product(i), producers[j])) memcpy(hashes + 32*j, f->digest, 32);
    }
    ok = cupidbuild_host_observer_require_unchanged(observer);
    if (ok && products == third) {
        stage_three = observer;
        return 1;
    }
done:
    return cupidbuild_host_observer_close(observer) && ok;
}

static int compare(const char *directory) {
    unsigned char hashes[5*32];
    char path[PATH_BYTES];
    return join(path, directory, "stage-three") && observe_stage(path, third, hashes, 0) &&
           join(path, directory, "stage-four") && observe_stage(path, fourth, hashes, 1) && stable();
}

static int bootstrap(const char *output, int sdk) {
    static const char *const names[] = {"stage-two", "stage-three", "stage-four"};
    static const char *const requests[] = {"stage-two.request", "stage-three.request", "stage-four.request"};
    static const size_t order[] = {2, 0, 4, 3, 1};
    unsigned char hashes[5*32];
    char previous[PATH_BYTES];
    size_t i, j;
    char digest[65];
    if (!inventory(sdk) || !fresh(root, output, workspace)) return 0;
    if (sdk) {
        if (!fresh(workspace, "bootstrap", stages)) return 0;
    } else strcpy(stages, workspace);
    for (i = 0; i < COUNT(inputs); i++) {
        if (!(inputs[i].flags & BOOT) && !sdk) continue;
        if (!cupidbuild_capture(checkout, inputs[i].path, &files[i])) return 0;
        if ((inputs[i].flags & BOOT) && !save(stages, inputs[i].path, files[i].bytes, files[i].size)) return 0;
    }
    if (!snapshot(digest) || !save(stages, "source-inputs.json", plan.data, plan.used) ||
        !join(previous, root, SEED) || !retain_sources() || !stable()) return 0;
    printf("Source inventory SHA-256 %s\n", digest);
    for (i = 0; i < COUNT(order); i++)
        memcpy(hashes + i*32, seeds[cupidbuild_host_execution_format()-1][order[i]].digest, 32);
    for (i = 0; i < 3; i++) {
        cupidbuild_file_t *products = i == 1 ? third : fourth;
        if (!generation(previous, names[i], requests[i], hashes, i == 0) ||
            !join(previous, stages, names[i]) || !observe_stage(previous, products, hashes, i == 2)) return 0;
        if (i == 0) for (j = 0; j < PRODUCTS; j++) free(products[j].bytes);
    }
    if (!inventory(sdk) || !stable()) return 0;
    printf("Stages three and four match byte for byte (%u objects and %u tools)\n",
           (unsigned)(PRODUCTS-COUNT(links)), (unsigned)COUNT(links));
    return 1;
}

#ifndef _WIN32
#include "sdk.inc"
#endif

int main(int argc, char **argv) {
    int ok;
    int build = argc == 5 && !strcmp(argv[1], "build-receipt");
    if (argc < 3 || argc > 6) return 2;
    root = argv[2];
    ok = cupidbuild_host_observer_open_source_quota(root, 4096, &checkout) && verify();
    if (ok) {
        if (!build && strcmp(argv[1], "plan")) puts("Verified both checked seed manifests and all 12 tools");
        if (build) {
            ok = (!strcmp(argv[4], "default") || !strcmp(argv[4], "custom")) &&
                 cupidbuild_object_receipt(root, checkout, !strcmp(argv[3], "plan") ? NULL : argv[3],
                                            !strcmp(argv[4], "default") ? CUPID_RECEIPT_IMAGE : CUPID_RECEIPT_KERNEL);
        } else if (argc == 3 && !strcmp(argv[1], "plan")) ok = cupidbuild_object_receipt(root, checkout, NULL, CUPID_RECEIPT_OBJECTS);
        else if (argc == 4 && !strcmp(argv[1], "record")) ok = cupidbuild_object_receipt(root, checkout, argv[3], CUPID_RECEIPT_OBJECTS);
        else if ((argc == 4 || argc == 5) && !strcmp(argv[1], "bootstrap")) {
            if (argc == 5) {
                ok = argv[4][0] >= '1' && argv[4][0] <= '8' && argv[4][1] == 0;
                if (!ok) fprintf(stderr, "Bootstrap jobs must be between 1 and 8\n");
#ifdef _WIN32
                else if (strcmp(argv[4], "2")) {
                    fprintf(stderr, "The checked Windows build request requires two workers\n");
                    ok = 0;
                }
#else
                else generation_workers = (unsigned int)(argv[4][0] - '0');
#endif
            }
            if (ok) ok = bootstrap(argv[3], 0);
        }
        else if (argc == 4 && !strcmp(argv[1], "compare")) ok = compare(argv[3]);
#ifndef _WIN32
        else if ((argc == 4 || argc == 5) && !strcmp(argv[1], "sdk")) ok = sdk(argv[3], NULL, argv[4]);
        else if ((argc == 5 || argc == 6) && !strcmp(argv[1], "stage-sdk")) ok = sdk(argv[3], argv[4], argv[5]);
#endif
        else ok = argc == 3 && !strcmp(argv[1], "verify");
    }
    if (stage_three && !cupidbuild_host_observer_close(stage_three)) ok = 0;
    if (frozen_sources && !cupidbuild_host_observer_close(frozen_sources)) ok = 0;
    if (!ok) fprintf(stderr, "CupidBuild bootstrap failed\n");
    return cupidbuild_host_observer_close(checkout) && ok ? 0 : 1;
}
