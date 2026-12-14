/**
 * @file object_receipt.cc
 * @brief Verify inputs and outputs before reusing objects, the kernel or a disk image.
 *
 * The link order identifies direct inputs. Kernel compiler profiles supply
 * per-source header lists. After a build, publish the new hashes only
 * while the observed checkout still matches.
 */
#include "object_receipt.h"
#include "observed_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
/* Reuse is local to this checkout. The build modes additionally bind the
 * generated tables, assembly, two-pass link and final publication inputs. */
#define RECEIPT "build/bootstrap/kernel-objects.bin"
#define ORDER_FILE "bootstrap/cupiddis-production-inputs.txt"
#define PROFILE_FILE "build/bootstrap/doom-cupidc-inputs.json"
typedef struct {
    char path[160];
    char input[164];
    int reuse;
} compile_record_t;
static compile_record_t records[512];

/* These are the same closed input sets used by compile-kernel. Only Doom
 * uses the whole discovered header profile. */
typedef struct {
    const char *source;
    const char *inputs[90];
    size_t count;
} cupidbuild_compile_closure_t;
#include "cupidbuild_compile_inputs.inc"

static const char *const kernel_inputs[] = {
    "link.ld", "src/boot/boot.asm", "src/kernel/cpu/isr.asm",
    "src/kernel/scheduler/context_switch.asm", "src/kernel/smp/smp_trampoline.S",
    "src/kernel/doom/raster_i386.asm", "bootstrap/artifact-size-policy.json"
};
static const char *const kernel_products[] = {
    "boot/boot.bin", "src/kernel/cpu/isr.o", "src/kernel/scheduler/context_switch.o",
    "src/kernel/doom/raster_i386.o", "kernel/smp_trampoline.bin", "src/kernel/smp/smp_trampoline.o",
    "kernel/util/bin_programs_gen.cc", "kernel/util/bin_programs_gen.o",
    "kernel/util/docs_programs_gen.cc", "kernel/util/docs_programs_gen.o",
    "kernel/util/demos_programs_gen.cc", "kernel/util/demos_programs_gen.o",
    "kernel/kernel.elf.pass1", "kernel/cpu/ksyms_data.cc", "kernel/cpu/ksyms_data.o",
    "kernel/kernel.elf", "kernel/kernel.bin"
};
static const char *const image_inputs[] = {
    "test_iso/big_pattern.asm", "test_iso/fixtures.manifest", "test_iso/fixtures/big.bin",
    "test_iso/fixtures/gen_big.sh", "test_iso/fixtures/jpeg_baseline_8x8.jpg",
    "test_iso/fixtures/long_named_file.txt", "test_iso/fixtures/readme.txt",
    "test_iso/fixtures/sub/nested.txt", "test_iso/hello.iso"
};

static int compile_paths(cupidbuild_file_t *order, size_t *count) {
    size_t start = 0, i;
    static const char *const other[] = {
        "src/kernel/scheduler/context_switch.o", "src/kernel/cpu/isr.o", "src/kernel/doom/raster_i386.o",
        "src/kernel/smp/smp_trampoline.o", "kernel/cpu/ksyms_data.o", "kernel/util/bin_programs_gen.o",
        "kernel/util/docs_programs_gen.o", "kernel/util/demos_programs_gen.o"
    };
    *count = 0;
    for (i = 0; i <= order->size; i++) {
        size_t n, j;
        char path[160];
        if (i != order->size && order->bytes[i] != '\n') continue;
        n = i-start;
        if (n && order->bytes[i-1] == '\r') n--;
        if (n >= sizeof(path)-1) return 0;
        memcpy(path, order->bytes+start, n);
        path[n] = 0;
        start = i+1;
        if (n < 3 || strcmp(path+n-2, ".o")) continue;
        for (j = 0; j < COUNT(other) && strcmp(path, other[j]); j++) {}
        if (j != COUNT(other)) continue;
        /* Only simple target names may enter Make's prerequisite list. */
        for (j = 0; j < n; j++) {
            char c = path[j];
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                  (c >= '0' && c <= '9') || c == '/' || c == '_' || c == '-' || c == '.')) return 0;
        }
        if (*count >= COUNT(records)) return 0;
        {
            compile_record_t *record = records + *count;
            const char *ext = NULL;
            if (!strncmp(path, "kernel/", 7) || !strncmp(path, "drivers/", 8) ||
                !strncmp(path, "toolchain/", 10)) ext = ".cc";
            else if (!strncmp(path, "src/apps/bin/", 13) && (n < 4 || strcmp(path+n-4, ".h.o"))) ext = ".cc";
            else if (!strncmp(path, "cupidos-txt/", 12)) ext = ".CTXT";
            else if (!strncmp(path, "demos/", 6)) ext = ".asm";
            else if (!strncmp(path, "god/", 4)) ext = ".DD";
            else ext = ""; /* Assets and headers keep the original suffix. */
            record->reuse = 0;
            strcpy(record->path, path);
            strcpy(record->input, path);
            strcpy(record->input+n-2, ext);
            (*count)++;
        }
    }
    return *count != 0;
}

static int unchanged(cupidbuild_host_observer_t *checkout) {
    if (cupidbuild_host_observer_require_source_unchanged(checkout)) return 1;
    fprintf(stderr, "Bootstrap inputs changed: %s\n", cupidbuild_host_observer_error(checkout));
    return 0;
}

static int publish_receipt(const char *root, cupidbuild_host_observer_t *checkout,
                           const unsigned char *data, size_t size) {
    cupidbuild_host_output_parent_t *parent = NULL;
    cupidbuild_host_transaction_t *tx = NULL;
    cupidbuild_host_snapshot_t snapshot;
    int ok = cupidbuild_host_output_parent_open_existing(root, RECEIPT, &parent) &&
             cupidbuild_host_output_transaction_open(root, ORDER_FILE, RECEIPT, parent, &tx) &&
             cupidbuild_host_candidate_store_open(tx, size) &&
             cupidbuild_host_candidate_store_write(tx, 0, data, size) &&
             cupidbuild_host_candidate_store_finish(tx, &snapshot) &&
             unchanged(checkout) && cupidbuild_host_publish(tx);
    if (!ok) fprintf(stderr, "Cannot install object receipt: %s\n", cupidbuild_host_error(tx));
    if (!cupidbuild_host_transaction_close(tx)) ok = 0;
    return cupidbuild_host_output_parent_close(parent) && ok;
}

/* A missing object or receipt is a cache miss. Use a separate observer for
 * optional reads so a miss cannot invalidate the required source snapshot. */
static int read_optional(const char *root, const char *path, cupidbuild_file_t *f) {
    uint64_t n;
    cupidbuild_host_observer_t *o = NULL;
    int ok = cupidbuild_host_observer_open(root, &o) &&
             cupidbuild_host_observer_file(o, path, 64u*1024u*1024u, &f->bytes, &n) &&
             cupidbuild_host_observer_require_unchanged(o);
    if (ok) {
        f->size = (size_t)n;
        cupidbuild_host_sha256_bytes(f->bytes, f->size, f->digest);
    }
    return cupidbuild_host_observer_close(o) && ok;
}

static int required_digest(cupidbuild_host_observer_t *checkout, const char *path,
                           unsigned char *out, int require_nonempty) {
    cupidbuild_host_stream_observation_t result;
    if (!cupidbuild_host_observer_file_stream(checkout, path, 64u*1024u*1024u, NULL, NULL, &result)) {
        fprintf(stderr, "Cannot hash %s: %s\n", path, cupidbuild_host_observer_error(checkout));
        return 0;
    }
    memcpy(out, result.sha256, 32);
    return !require_nonempty || result.size != 0;
}

/* Hash shared header bytes once per planning or recording process. */
static const char *header_names[512];
static unsigned char header_hashes[512][32];
static size_t header_count;

static int object_key(cupidbuild_host_observer_t *checkout, const char *source,
                      const unsigned char *profile, unsigned char *out) {
    unsigned char parts[1 + COUNT(cupidbuild_compile_closures[0].inputs)][32];
    size_t i, j, n;
    if (!required_digest(checkout, source, parts[0], 0)) return 0;
    for (i = 0; i < COUNT(cupidbuild_compile_closures); i++) {
        const cupidbuild_compile_closure_t *closure = cupidbuild_compile_closures + i;
        if (strcmp(source, closure->source)) continue;
        if (!closure->count || closure->count > COUNT(closure->inputs)) return 0;
        n = 1;
        for (j = 0; j < closure->count; j++) {
            const char *path = closure->inputs[j];
            size_t k;
            if (!strcmp(source, path)) continue;
            for (k = 0; k < header_count && strcmp(header_names[k], path); k++) {}
            if (k == header_count) {
                if (k == COUNT(header_names) || !required_digest(checkout, path, header_hashes[k], 0))
                    return 0;
                header_names[header_count++] = path;
            }
            memcpy(parts[n++], header_hashes[k], 32);
        }
        cupidbuild_host_sha256_bytes((const unsigned char *)parts, n*32, out);
        return 1;
    }
    if (!strncmp(source, "kernel/", 7) || !strncmp(source, "drivers/", 8) ||
        !strncmp(source, "toolchain/", 10)) {
        memcpy(parts[1], profile, 32);
        cupidbuild_host_sha256_bytes((const unsigned char *)parts, 64, out);
    } else memcpy(out, parts[0], 32);
    return 1;
}

static int image_digest(cupidbuild_host_observer_t *observer, unsigned char *out) {
    cupidbuild_host_stream_observation_t image;
    const uint64_t size = 200u * 1048576u;
    if (!cupidbuild_host_observer_file_stream(observer, "cupidos.img", size, NULL, NULL, &image)
        || image.size != size) return 0;
    memcpy(out, image.sha256, 32);
    return 1;
}

/* Optional product reads have their own observer. A missing, truncated
 * or edited output must leave the source observer usable for a rebuild. */
static int products_match(const char *root, const unsigned char *saved, int disk) {
    cupidbuild_host_observer_t *observer = NULL;
    unsigned char digest[32];
    size_t i;
    int ok = cupidbuild_host_observer_open_source_quota(root, 128, &observer);
    if (disk) {
        ok = ok && image_digest(observer, digest) && !memcmp(saved, digest, 32);
    } else {
        for (i = 0; ok && i < COUNT(kernel_products); i++)
            ok = required_digest(observer, kernel_products[i], digest, 1) &&
                 !memcmp(saved + 32*i, digest, 32);
    }
    if (ok) ok = unchanged(observer);
    return cupidbuild_host_observer_close(observer) && ok;
}

int cupidbuild_object_receipt(const char *root, cupidbuild_host_observer_t *checkout,
                              const char *expected, cupidbuild_receipt_mode_t mode) {
    static const char *const common[] = {
        "Makefile", "bootstrap/seeds/release.json", "bootstrap/host/driver.cc",
        "toolchain/cupidbuild/observed_file.cc", "toolchain/cupidbuild/observed_file.h",
        "toolchain/cupidbuild/object_receipt.cc", "toolchain/cupidbuild/object_receipt.h",
        ORDER_FILE
    };
    static const char *const build_controls[] = {
        "bootstrap/host/Makefile", "bootstrap/host/blocks.asm",
        "toolchain/cupidbuild_compile_inputs.inc",
#ifdef _WIN32
        "build/host-i386-windows/cupidbuild.exe"
#else
        "build/host-i386-linux/cupidbuild.elf"
#endif
    };
    /* Common key, object inputs, kernel and image inputs, object outputs,
     * kernel products, disk and final checksum. Keep offsets fixed across
     * custom/default disk requests so they can share compiled objects. */
    static unsigned char data[12 + 32 * (COUNT(common) + COUNT(build_controls) +
        2 * COUNT(records) + COUNT(kernel_inputs) + COUNT(image_inputs) + COUNT(kernel_products) + 3)];
    uint32_t format = cupidbuild_host_execution_format();
    cupidbuild_file_t order, old;
    unsigned char digest[32], profile[32];
    char key[65];
    size_t count, i, size = 12, base, kernel_size, products, total, hits = 0;
    int valid, kernel = 0, image = 0;
    int build = mode != CUPID_RECEIPT_OBJECTS;
    memcpy(data, build ? "CUPBLD2\n" : "CUPINC2\n", 8);
    memcpy(data + 8, &format, 4);
    for (i = 0; i + 1 < COUNT(common); i++) {
        if (!required_digest(checkout, common[i], data + size, 0)) return 0;
        size += 32;
    }
    if (!cupidbuild_capture(checkout, ORDER_FILE, &order)) return 0;
    valid = compile_paths(&order, &count);
    free(order.bytes);
    if (!valid) return 0;
    memcpy(data + size, order.digest, 32);
    size += 32;
    if (!required_digest(checkout, PROFILE_FILE, profile, 1)) return 0;
    if (build) {
        for (i = 0; i < COUNT(build_controls); i++) {
            if (!required_digest(checkout, build_controls[i], data + size, 1)) return 0;
            size += 32;
        }
    } else {
        memcpy(data + size, profile, 32);
        size += 32;
    }
    base = size;
    for (i = 0; i < count; i++) {
        if (build) {
            if (!object_key(checkout, records[i].input, profile, data + size)) return 0;
        } else if (!required_digest(checkout, records[i].input, data + size, 0)) return 0;
        size += 32;
    }
    if (build) {
        memcpy(data + size, profile, 32);
        size += 32;
        for (i = 0; i < COUNT(kernel_inputs); i++) {
            if (!required_digest(checkout, kernel_inputs[i], data + size, 1)) return 0;
            size += 32;
        }
    }
    kernel_size = size;
    if (build) {
        for (i = 0; i < COUNT(image_inputs); i++) {
            if (!required_digest(checkout, image_inputs[i], data + size, 0)) return 0;
            size += 32;
        }
    }
    products = size + 32 * count;
    total = products + (build ? 32 * (COUNT(kernel_products) + 1) : 0);
    cupidbuild_host_sha256_bytes(data, size, digest);
    cupidbuild_hex(digest, key);
    if (expected) {
        if (strcmp(key, expected)) {
            fprintf(stderr, "Kernel inputs changed during compilation. Run make incremental again.\n");
            return 0;
        }
        for (i = 0; i < count; i++) {
            if (!required_digest(checkout, records[i].path, data + size, 1)) return 0;
            size += 32;
        }
        if (build) {
            for (i = 0; i < COUNT(kernel_products); i++) {
                if (!required_digest(checkout, kernel_products[i], data + size, 1)) return 0;
                size += 32;
            }
            if (mode == CUPID_RECEIPT_IMAGE && !image_digest(checkout, data + size)) return 0;
            size += 32;
        }
        if (size != total) return 0;
        cupidbuild_host_sha256_bytes(data, size, data + size);
        return publish_receipt(root, checkout, data, size + 32);
    }
    if (read_optional(root, RECEIPT, &old)) {
        valid = old.size == total + 32 && !memcmp(old.bytes, data, base);
        if (valid) {
            cupidbuild_host_sha256_bytes(old.bytes, old.size-32, digest);
            valid = !memcmp(digest, old.bytes+old.size-32, 32);
        }
        for (i = 0; valid && i < count; i++) {
            cupidbuild_file_t f;
            if (memcmp(old.bytes+base+i*32, data+base+i*32, 32)) continue;
            if (!read_optional(root, records[i].path, &f)) continue;
            records[i].reuse = !memcmp(f.digest, old.bytes+size+i*32, 32);
            hits += records[i].reuse;
            free(f.bytes);
        }
        if (build && valid && hits == count && !memcmp(old.bytes, data, kernel_size)) {
            kernel = products_match(root, old.bytes + products, 0);
            image = kernel && mode == CUPID_RECEIPT_IMAGE && !memcmp(old.bytes, data, size) &&
                    products_match(root, old.bytes + total - 32, 1);
        }
        free(old.bytes);
    }
    if (!unchanged(checkout)) return 0;
    printf("%s", key);
    if (image) printf(" image");
    else if (kernel) printf(" kernel");
    for (i = 0; i < count; i++) if (records[i].reuse) printf(" %s", records[i].path);
    puts(" ready");
    return 1;
}
