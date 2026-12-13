/**
 * @file checkout.cc
 * @brief Save the listed project files as the next work disk's HomeFS.
 *
 * Read the project inventory in files.lst and pack its directories and
 * files into a HomeFS archive. Write the pending archive before renaming
 * it to build/checkout.sys.
 */
#include "user/cupid.h"

#define PROJECT "/home/project/"
#define LIST PROJECT "bootstrap/guest/workdisk/files.lst"
#define OUTPUT PROJECT "build/checkout.sys"
#define PENDING PROJECT "build/.checkout-pending.sys"
#define MAX_DEPTH 32u
#define BLOCK_SIZE 65536u

typedef struct {
    const char *name;
    uint32_t first_child;
    uint32_t next;
    int directory;
} entry_t;

typedef struct archive_block {
    struct archive_block *next;
    uint32_t used;
    char bytes[BLOCK_SIZE];
} archive_block_t;

typedef struct {
    entry_t *entries;
    uint32_t count;
    archive_block_t *first;
    archive_block_t *last;
} archive_t;

static void report(const char *text) {
    __sys->serial_write_string(text);
    if (__sys->print)
        __sys->print(text);
}

static int write_bytes(int fd, const void *data, uint32_t size) {
    const char *bytes = data;
    while (size) {
        int n = write(fd, bytes, size);
        if (n <= 0 || (uint32_t)n > size)
            return 0;
        size -= (uint32_t)n;
        bytes += n;
    }
    return 1;
}

/* Closing any HomeFS handle can save a dirty tree. Finish reading every
   source before opening the output, so those closes need no snapshot. */
static int append_bytes(archive_t *archive, const void *data, uint32_t size) {
    const char *bytes = data;
    while (size) {
        archive_block_t *block = archive->last;
        if (!block || block->used == BLOCK_SIZE) {
            block = malloc(sizeof(*block));
            if (!block)
                return 0;
            block->used = 0u;
            block->next = NULL;
            if (archive->last)
                archive->last->next = block;
            else
                archive->first = block;
            archive->last = block;
        }
        uint32_t chunk = BLOCK_SIZE - block->used;
        if (chunk > size)
            chunk = size;
        memcpy(block->bytes + block->used, bytes, chunk);
        block->used += chunk;
        bytes += chunk;
        size -= chunk;
    }
    return 1;
}

static int record(archive_t *archive, uint32_t parent, int directory,
                  const char *name, uint32_t size) {
    uint32_t header[] = {parent, (uint32_t)directory, size, strlen(name)};
    return append_bytes(archive, header, sizeof(header)) && append_bytes(archive, name, header[3]);
}

static int copy_source(archive_t *archive, uint32_t parent, const char *name, const char *path) {
    cupid_stat_t info;
    if (stat(path, &info) < 0 || info.type != VFS_TYPE_FILE)
        return 0;
    int source = open(path, O_RDONLY);
    if (source < 0)
        return 0;
    int ok = record(archive, parent, 0, name, info.size);
    static char buffer[8192];
    uint32_t left = info.size;
    while (ok && left) {
        uint32_t chunk = left < sizeof(buffer) ? left : sizeof(buffer);
        int n = read(source, buffer, chunk);
        ok = n > 0 && (uint32_t)n <= chunk && append_bytes(archive, buffer, (uint32_t)n);
        if (ok)
            left -= (uint32_t)n;
    }
    if (ok)
        ok = read(source, buffer, 1u) == 0;
    if (close(source) < 0)
        ok = 0;
    return ok;
}

static int add_source(archive_t *archive, char *relative) {
    char path[VFS_MAX_PATH] = PROJECT;
    uint32_t length = strlen(relative);
    if (!length || length > sizeof(path) - sizeof(PROJECT) || strncmp(relative, "build/", 6u) == 0)
        return 0;
    memcpy(path + sizeof(PROJECT) - 1u, relative, length + 1u);
    uint32_t parent = 1u;  /* project under the unnamed HomeFS root */
    for (uint32_t depth = 2u; depth <= MAX_DEPTH; depth++) {
        char *end = relative;
        while (*end && *end != '/')
            end++;
        int directory = *end == '/';
        *end = '\0';
        if (!*relative || (uint32_t)(end - relative) >= VFS_MAX_NAME ||
            strcmp(relative, ".") == 0 || strcmp(relative, "..") == 0)
            return 0;
        entry_t *owner = &archive->entries[parent];
        uint32_t id = owner->first_child;
        while (id && strcmp(archive->entries[id].name, relative) != 0)
            id = archive->entries[id].next;
        if (id) {
            if (!directory || !archive->entries[id].directory)
                return 0;
        } else {
            id = archive->count++;
            archive->entries[id] = (entry_t){relative, 0u, owner->first_child, directory};
            owner->first_child = id;
            if (!directory) {
                if (copy_source(archive, parent, relative, path))
                    return 1;
                report("[checkout] failed while archiving ");
                report(path);
                report("\n");
                return 0;
            }
            if (!record(archive, parent, 1, relative, 0u))
                return 0;
        }
        parent = id;
        relative = end + 1;
    }
    return 0;
}

static int read_project(archive_t *archive, char *list, uint32_t size) {
    if (!record(archive, 0xffffffffu, 1, "", 0u) || !record(archive, 0u, 1, "project", 0u))
        return 0;
    archive->count = 2u;
    archive->entries[1] = (entry_t){"project", 0u, 0u, 1};
    char *row = list;
    for (uint32_t i = 0u; i < size; i++) {
        if (list[i] == '\n') {
            list[i] = '\0';
            if (!add_source(archive, row))
                return 0;
            row = list + i + 1u;
        }
    }
    /* Match the host archive and avoid a full snapshot at the first mkdir. */
    if (!record(archive, 0u, 1, "bin", 0u))
        return 0;
    archive->count++;
    return 1;
}

static int publish_checkout(cupid_syscall_table_t *sys) {
    cupid_stat_t info;
    if (stat(LIST, &info) < 0 || info.type != VFS_TYPE_FILE || info.size == 0u ||
        info.size >= 0x7fffffffu)
        return 0;
    char *list = malloc(info.size);
    if (!list)
        return 0;
    archive_t archive = {0};
    int ok = 0;
    if (sys->vfs_read_all(LIST, list, info.size) != (int)info.size || list[info.size - 1u] != '\n')
        goto done;
    /* Each slash and newline can add at most one entry to the two roots. */
    uint32_t slots = 2u;
    for (uint32_t i = 0u; i < info.size; i++) {
        if (!list[i] || list[i] == '\r')
            goto done;
        if (list[i] == '/' || list[i] == '\n')
            slots++;
    }
    if (slots > 0xffffffffu / sizeof(entry_t))
        goto done;
    archive.entries = malloc(slots * sizeof(entry_t));
    if (!archive.entries || !read_project(&archive, list, info.size))
        goto done;
    int fd = open(PENDING, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        goto done;
    uint32_t header[] = {0x31465348u, 1u, archive.count};
    ok = write_bytes(fd, header, sizeof(header));
    while (ok && archive.first) {
        archive_block_t *block = archive.first;
        ok = write_bytes(fd, block->bytes, block->used);
        archive.first = block->next;
        free(block);
    }
    if (ok)
        ok = sys->vfs_rename(PENDING, OUTPUT) == 0;
    close(fd);
    if (!ok)
        sys->vfs_unlink(PENDING);
done:
    while (archive.first) {
        archive_block_t *next = archive.first->next;
        free(archive.first);
        archive.first = next;
    }
    if (archive.entries)
        free(archive.entries);
    free(list);
    return ok;
}

void checkout_archive_run(cupid_syscall_table_t *sys) {
    if (!sys || sys->version != CUPID_SYSCALL_VERSION || sys->table_size < sizeof(*sys))
        return;
    cupid_init(sys);
    report(publish_checkout(sys)
        ? "[checkout] wrote " OUTPUT "\n" : "[checkout] could not publish " OUTPUT "\n");
}
