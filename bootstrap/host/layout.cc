/**
 * @file layout.cc
 * @brief Prepare the source paths understood by the checked host tools.
 *
 * The editable checkout owns each input. Only its name changes in the
 * seed workspace. Compare bytes before publishing so a second Make run
 * can reuse unchanged objects even after a checkout changes timestamps.
 */

#include "cupidbuild/observed_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
int cupid_linux_syscall2(int number, unsigned int first, unsigned int second);
#endif

#define MAP "bootstrap/host/source-paths.txt"
#define SOURCES "bootstrap/guest/workdisk/source-files.lst"
#define EXTRA "bootstrap/host/extra-files.txt"
#define VIEW "build/seed/"
#define MAX_PATHS 4096u

typedef struct {
    const char *source;
    const char *target;
    int used;
} mapping_t;

static mapping_t mappings[MAX_PATHS];
static size_t count;
static unsigned int changes;
static const char *root;
static cupidbuild_host_observer_t *inputs;

static char *lines(const char *file, char **last) {
    cupidbuild_file_t data;
    if (!cupidbuild_capture(inputs, file, &data)) return NULL;
    if (!data.size || data.bytes[data.size-1] != '\n' || memchr(data.bytes, 0, data.size)) {
        fprintf(stderr, "Invalid layout inventory: %s\n", file);
        free(data.bytes);
        return NULL;
    }
    *last = (char *)data.bytes + data.size - 1;
    return (char *)data.bytes;
}

static int safe_name(const char *name) {
    const char *p = name;
    if (!*p || *p == '/' || strstr(p, "..") || strstr(p, "//") || !strncmp(p, "build/", 6)) return 0;
    for (; *p; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
            (*p >= '0' && *p <= '9') || strchr("/_.-", *p)) continue;
        return 0;
    }
    return 1;
}

static int load_map(char *line, char *last) {
    while (line) {
        char *end = strchr(line, '\n');
        char *source;
        size_t i;
        if (!end || count == MAX_PATHS) return 0;
        *end = 0;
        source = strchr(line, ' ');
        if (!source) return 0;
        *source++ = 0;
        if (!safe_name(line) || !safe_name(source)) return 0;
        for (i = 0; i < count; i++) {
            if (!strcmp(mappings[i].source, source) || !strcmp(mappings[i].target, line)) return 0;
        }
        mappings[count].source = source;
        mappings[count++].target = line;
        if (end == last) break;
        line = end + 1;
    }
    return count > 0;
}

/* A missing output must not poison the required source observer. */
static int same_file(const char *path, cupidbuild_file_t *input) {
    FILE *file = fopen(path, "rb");
    static unsigned char buffer[65536];
    size_t offset = 0;
    int same;
    if (!file) return 0;
    while (offset < input->size) {
        size_t n = input->size - offset;
        if (n > sizeof(buffer)) n = sizeof(buffer);
        if (fread(buffer, 1, n, file) != n || memcmp(buffer, input->bytes + offset, n)) break;
        offset += n;
    }
    same = offset == input->size && fread(buffer, 1, 1, file) == 0 && !ferror(file);
    return fclose(file) == 0 && same;
}

static int publish(const char *source, const char *target, cupidbuild_file_t *input) {
    cupidbuild_host_output_parent_t *parent = NULL;
    cupidbuild_host_transaction_t *tx = NULL;
    cupidbuild_host_snapshot_t snapshot;
    size_t offset = 0;
    int ok = cupidbuild_host_output_parent_prepare(root, target, &parent) &&
             cupidbuild_host_output_transaction_open(root, source, target, parent, &tx) &&
             cupidbuild_host_candidate_store_open(tx, input->size);
    while (ok && offset < input->size) {
        size_t n = input->size - offset;
        if (n > 65536u) n = 65536u;
        ok = cupidbuild_host_candidate_store_write(tx, offset, input->bytes + offset, n);
        offset += n;
    }
    if (ok) ok = cupidbuild_host_candidate_store_finish(tx, &snapshot) && cupidbuild_host_publish(tx);
    if (!ok) fprintf(stderr, "Cannot publish %s: %s\n", target, cupidbuild_host_error(tx));
    if (!cupidbuild_host_transaction_close(tx)) ok = 0;
    return cupidbuild_host_output_parent_close(parent) && ok;
}

static int stage(const char *source) {
    const char *name = source;
    char target[512], absolute[4096];
    cupidbuild_file_t input;
    size_t i;
    int ok = 1;
    if (!safe_name(source)) return 0;
    for (i = 0; i < count; i++) {
        if (!strcmp(source, mappings[i].source)) {
            if (mappings[i].used) return 0;
            name = mappings[i].target;
            mappings[i].used = 1;
            break;
        }
    }
    if (sizeof(VIEW) + strlen(name) > sizeof(target) ||
        strlen(root) + 1 + sizeof(VIEW) + strlen(name) > sizeof(absolute)) return 0;
    snprintf(target, sizeof(target), "%s%s", VIEW, name);
    snprintf(absolute, sizeof(absolute), "%s/%s", root, target);
    uint64_t length;
    if (!cupidbuild_host_observer_file(inputs, source, 64u*1024u*1024u, &input.bytes, &length))
        return 0;
    input.size = (size_t)length;
    if (!same_file(absolute, &input)) {
        ok = publish(source, target, &input);
        changes++;
    }
    free(input.bytes);
#ifndef _WIN32
    if (ok && !strncmp(name, "bootstrap/seeds/i386-linux/", sizeof("bootstrap/seeds/i386-linux/")-1) && strstr(name, ".elf"))
        ok = cupid_linux_syscall2(15, (unsigned int)absolute, 0755u) == 0;
#endif
    return ok;
}

static int inventory(const char *file) {
    char *last = NULL;
    char *data = lines(file, &last);
    char *line = data;
    int ok = data != NULL;
    while (ok) {
        char *end = strchr(line, '\n');
        if (!end) { ok = 0; break; }
        *end = 0;
        ok = stage(line);
        if (!ok) fprintf(stderr, "Failed to stage %s from %s\n", line, file);
        if (end == last) break;
        line = end + 1;
    }
    free(data);
    return ok;
}

int main(int argc, char **argv) {
    char *map, *last = NULL;
    int ok;
    size_t i;
    if (argc != 2) return 2;
    root = argv[1];
    if (!cupidbuild_host_observer_open_source_quota(root, MAX_PATHS, &inputs)) return 1;
    map = lines(MAP, &last);
    ok = map && load_map(map, last) && inventory(SOURCES) && inventory(EXTRA);
    for (i = 0; ok && i < count; i++) {
        if (!mappings[i].used) {
            fprintf(stderr, "Missing checkout entry: %s\n", mappings[i].source);
            ok = 0;
        }
    }
    if (ok) ok = cupidbuild_host_observer_require_source_unchanged(inputs);
    if (!ok) fprintf(stderr, "Source layout failed: %s\n", cupidbuild_host_observer_error(inputs));
    free(map);
    if (!cupidbuild_host_observer_close(inputs)) ok = 0;
    if (ok) printf("Seed workspace: %u files updated\n", changes);
    return ok ? 0 : 1;
}
