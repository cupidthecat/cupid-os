/**
 * @file object_receipt.cc
 * @brief Check input and output hashes before reusing kernel objects.
 *
 * The link order identifies the direct inputs. A change to any shared
 * input invalidates the whole receipt. After a build, publish the new
 * hashes only while the observed checkout still matches.
 */
#include "object_receipt.h"
#include "observed_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
/* The optional incremental target keeps one receipt for direct C objects and embedded files.
 * The shared key covers the profile (all header bytes and names), tool release,
 * host, recipes and link order. Generated sources and wrappers always rebuild. */
#define RECEIPT "build/bootstrap/kernel-objects.bin"
#define ORDER_FILE "bootstrap/cupiddis-production-inputs.txt"
#define PROFILE_FILE "build/bootstrap/doom-cupidc-inputs.json"
typedef struct {
    char path[160];
    char input[164];
    int reuse;
} compile_record_t;
static compile_record_t records[512];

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
    cupidbuild_file_t f;
    if (!cupidbuild_capture(checkout, path, &f)) return 0;
    memcpy(out, f.digest, 32);
    free(f.bytes);
    return !require_nonempty || f.size != 0;
}

int cupidbuild_object_receipt(const char *root, cupidbuild_host_observer_t *checkout,
                              const char *expected) {
    static const char *const common[] = {
        "Makefile", "bootstrap/seeds/release.json", "bootstrap/host/driver.cc",
        "toolchain/cupidbuild/observed_file.cc", "toolchain/cupidbuild/observed_file.h",
        "toolchain/cupidbuild/object_receipt.cc", "toolchain/cupidbuild/object_receipt.h",
        PROFILE_FILE, ORDER_FILE
    };
    /* Magic and host, common hashes, input hashes, object hashes, final checksum. */
    static unsigned char data[12 + 32 * (COUNT(common) + 2 * COUNT(records) + 1)];
    uint32_t format = cupidbuild_host_execution_format();
    cupidbuild_file_t order, old;
    unsigned char digest[32];
    char key[65];
    size_t count, i, size = 12, base;
    int valid;
    memcpy(data, "CUPINC1\n", 8);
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
    base = size;
    for (i = 0; i < count; i++) {
        if (!required_digest(checkout, records[i].input, data + size, 0)) return 0;
        size += 32;
    }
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
        cupidbuild_host_sha256_bytes(data, size, data + size);
        return publish_receipt(root, checkout, data, size + 32);
    }
    if (read_optional(root, RECEIPT, &old)) {
        valid = old.size == base + 64 * count + 32 && !memcmp(old.bytes, data, base);
        if (valid) {
            cupidbuild_host_sha256_bytes(old.bytes, old.size-32, digest);
            valid = !memcmp(digest, old.bytes+old.size-32, 32);
        }
        for (i = 0; valid && i < count; i++) {
            cupidbuild_file_t f;
            if (memcmp(old.bytes+base+i*32, data+base+i*32, 32)) continue;
            if (!read_optional(root, records[i].path, &f)) continue;
            records[i].reuse = !memcmp(f.digest, old.bytes+size+i*32, 32);
            free(f.bytes);
        }
        free(old.bytes);
    }
    if (!unchanged(checkout)) return 0;
    printf("%s", key);
    for (i = 0; i < count; i++) if (records[i].reuse) printf(" %s", records[i].path);
    puts(" ready");
    return 1;
}
