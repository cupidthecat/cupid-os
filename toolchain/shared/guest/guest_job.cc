/**
 * @file guest_job.cc
 * @brief Adapt Cupid OS files and memory to toolchain jobs.
 *
 * Resolve project paths, parse request lines and stage output under
 * /home or /tmp before renaming it. The allocator caches up to 8 MiB
 * of released blocks and retries allocation after draining the cache.
 */

#include "guest_job.h"

#define GUEST_ENOENT (-2)
#define GUEST_ENOSPC (-28)
#define HOME_PREFIX "/home/"
#define TEMP_PREFIX "/tmp/"

char *cupid_guest_next_job_line(char **cursor, char *end) {
    char *line = *cursor;
    if (line >= end)
        return NULL;
    char *stop = line;
    while (stop < end && *stop != '\n') {
        if (*stop == '\r' || *stop == '\0')
            return NULL;
        stop++;
    }
    if (stop == line)
        return NULL;
    *stop = '\0';
    *cursor = stop < end ? stop + 1 : stop;
    return line;
}

const char *cupid_guest_project_path(cupid_syscall_table_t *sys, const char *directory,
                                    const char *name, char absolute[VFS_MAX_PATH]) {
    if (!name[0])
        return NULL;
    if (!directory || name[0] == '/')
        return name;
    size_t prefix = sys->strlen(directory);
    size_t length = sys->strlen(name);
    size_t separator = prefix > 1u;
    if (prefix + separator + length >= VFS_MAX_PATH)
        return NULL;
    sys->memcpy(absolute, directory, prefix);
    if (separator)
        absolute[prefix++] = '/';
    sys->memcpy(absolute + prefix, name, length + 1u);
    return absolute;
}

int cupid_guest_read_root(cupid_syscall_table_t *sys, char **cursor, char *end,
                          const char *fallback, const char *project_directory,
                          char absolute[VFS_MAX_PATH], const char **root) {
    *root = fallback;
    if (end - *cursor < 5 || sys->strncmp(*cursor, "root ", 5u) != 0)
        return 1;
    char *line = cupid_guest_next_job_line(cursor, end);
    if (!line)
        return 0;
    const char *name = line + 5;
    const char *resolved = project_directory && sys->strcmp(name, ".") == 0
                               ? project_directory
                               : cupid_guest_project_path(sys, project_directory, name, absolute);
    if (!resolved)
        return 0;
    ctool_path_t path = {ctool_string(resolved)};
    if (path.text.size >= VFS_MAX_PATH || !ctool_path_is_canonical(&path))
        return 0;
    *root = path.text.size == 1u ? "" : path.text.data;
    return 1;
}

ctool_u32 cupid_guest_output_prefix(cupid_syscall_table_t *sys, ctool_string_t path) {
    if (path.size > sizeof(HOME_PREFIX) - 1u &&
        sys->strncmp(path.data, HOME_PREFIX, sizeof(HOME_PREFIX) - 1u) == 0)
        return sizeof(HOME_PREFIX) - 1u;
    if (path.size > sizeof(TEMP_PREFIX) - 1u &&
        sys->strncmp(path.data, TEMP_PREFIX, sizeof(TEMP_PREFIX) - 1u) == 0)
        return sizeof(TEMP_PREFIX) - 1u;
    return 0u;
}

int cupid_guest_read_path_lines(cupid_syscall_table_t *sys, char **cursor, char *end,
                               ctool_path_t *paths, ctool_u32 count) {
    if (count == 0u)
        return 0;
    for (ctool_u32 i = 0; i < count; i++) {
        char *line = cupid_guest_next_job_line(cursor, end);
        if (!line)
            return 0;
        ctool_path_t path = {ctool_string(line)};
        if (path.text.size >= VFS_MAX_PATH || !ctool_path_is_canonical(&path))
            return 0;
        paths[i] = path;
    }
    return cupid_guest_output_prefix(sys, paths[count - 1u].text) != 0u;
}

int cupid_guest_read_request(cupid_syscall_table_t *sys, const cupid_guest_request_t *job,
                             char *file, ctool_u32 capacity) {
    if (!job->text.data)
        return sys->vfs_read_text(job->path, file, capacity);
    if (job->text.size >= capacity)
        return GUEST_ENOSPC;
    sys->memcpy(file, job->text.data, job->text.size);
    file[job->text.size] = '\0';
    return (int)job->text.size;
}

int cupid_guest_read_paths(cupid_syscall_table_t *sys, const cupid_guest_request_t *job,
                          char *file, ctool_u32 capacity, ctool_path_t *paths, ctool_u32 count) {
    int size = cupid_guest_read_request(sys, job, file, capacity);
    if (size < 1 || (ctool_u32)size >= capacity)
        return 0;
    char *cursor = file;
    char *end = file + size;
    return cupid_guest_read_path_lines(sys, &cursor, end, paths, count) && cursor == end;
}

int cupid_guest_read_path_job(cupid_syscall_table_t *sys, const cupid_guest_request_t *job,
                              char *file, ctool_invocation_request_t *invocation) {
    ctool_path_t paths[2];
    if (!cupid_guest_read_paths(sys, job, file, CUPID_GUEST_PATH_JOB_BYTES, paths, 2u))
        return 0;
    invocation->input_path = paths[0].text;
    invocation->output_path = paths[1].text;
    return 1;
}

ctool_u32 cupid_guest_read_object_list(cupid_syscall_table_t *sys, char *cursor, char *end,
                                        const char *reserved_leaf, const char *project_directory,
                                        char *output_paths, ctool_invocation_request_t *items) {
    ctool_u32 count = 0u;
    while (cursor < end && count < CUPID_GUEST_OBJECT_LIST_LIMIT) {
        char *source = cupid_guest_next_job_line(&cursor, end);
        char *destination = cupid_guest_next_job_line(&cursor, end);
        if (!source || !destination)
            return 0u;
        const char *resolved = cupid_guest_project_path(
            sys, project_directory, destination, output_paths ? output_paths + count * VFS_MAX_PATH : NULL);
        if (!resolved)
            return 0u;
        ctool_path_t paths[2] = {{ctool_string(source)}, {ctool_string(resolved)}};
        if (paths[0].text.size <= 1u || paths[0].text.size >= VFS_MAX_PATH ||
            paths[1].text.size >= VFS_MAX_PATH || !ctool_path_is_canonical(&paths[0]) ||
            !ctool_path_is_canonical(&paths[1]) || !cupid_guest_output_prefix(sys, paths[1].text))
            return 0u;
        ctool_string_t output = paths[1].text;
        if (sys->strcmp(output.data + output.size - 2u, ".o") != 0 ||
            (reserved_leaf && sys->strcmp(
                output.data + cupid_guest_output_prefix(sys, output), reserved_leaf) == 0))
            return 0u;
        for (ctool_u32 i = 0; i < count; i++) {
            if (sys->strcmp(items[i].output_path.data, output.data) == 0)
                return 0u;
        }
        items[count++] = (ctool_invocation_request_t){paths[0].text, output};
    }
    return cursor == end ? count : 0u;
}

static ctool_status_t file_failure(int status) {
    if (status == GUEST_ENOENT)
        return CTOOL_ERR_NOT_FOUND;
    if (status == GUEST_ENOSPC)
        return CTOOL_ERR_LIMIT;
    return CTOOL_ERR_IO;
}

/* The checked compiler names files relative to the seed root. The work
 * disk stores one editable copy at the checkout path. Other projects and
 * mounted source bundles do not use this mapping. */
#define CHECKOUT_ROOT "/home/project/"
#define CHECKOUT_MAP CHECKOUT_ROOT "bootstrap/host/source-paths.txt"
#define CHECKOUT_MAX_PATHS 1024u

typedef struct {
    char *name;
    char *source;
} checkout_path_t;

static checkout_path_t checkout_paths[CHECKOUT_MAX_PATHS];
static char checkout_map[65536];
static int checkout_count = -1;

static int load_checkout_paths(cupid_syscall_table_t *sys) {
    cupid_stat_t st;
    if (sys->vfs_stat(CHECKOUT_MAP, &st) == GUEST_ENOENT)
        return 0;
    int bytes = sys->vfs_read_all(CHECKOUT_MAP, checkout_map, sizeof(checkout_map) - 1u);
    if (bytes <= 0 || bytes >= (int)sizeof(checkout_map) || checkout_map[bytes - 1] != '\n')
        return -2;
    char *cursor = checkout_map;
    char *end = cursor + bytes;
    int n = 0;
    while (cursor < end) {
        char *name = cupid_guest_next_job_line(&cursor, end);
        if (!name || (unsigned)n == CHECKOUT_MAX_PATHS)
            return -2;
        char *source = name;
        while (*source && *source != ' ')
            source++;
        if (!*source || source == name || !source[1])
            return -2;
        *source++ = '\0';
        if (n && sys->strcmp(checkout_paths[n - 1].name, name) >= 0)
            return -2;
        checkout_paths[n].name = name;
        checkout_paths[n].source = source;
        n++;
    }
    return n;
}

static ctool_status_t checkout_path(cupid_syscall_table_t *sys, char path[VFS_MAX_PATH]) {
    size_t base = sizeof(CHECKOUT_ROOT) - 1u;
    if (sys->strncmp(path, CHECKOUT_ROOT, base) != 0)
        return CTOOL_OK;
    if (checkout_count == -1)
        checkout_count = load_checkout_paths(sys);
    if (checkout_count < 0)
        return CTOOL_ERR_INPUT;

    int low = 0, high = checkout_count;
    while (low < high) {
        int mid = low + (high - low) / 2;
        int order = sys->strcmp(path + base, checkout_paths[mid].name);
        if (order < 0)
            high = mid;
        else if (order > 0)
            low = mid + 1;
        else {
            const char *source = checkout_paths[mid].source;
            size_t size = sys->strlen(source);
            if (size >= VFS_MAX_PATH - base)
                return CTOOL_ERR_LIMIT;
            sys->memcpy(path + base, source, size + 1u);
            ctool_path_t mapped = {ctool_string(path)};
            return ctool_path_is_canonical(&mapped) ? CTOOL_OK : CTOOL_ERR_PATH;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t input_path(const cupid_guest_io_t *io, ctool_string_t logical,
                                 char path[VFS_MAX_PATH]) {
    ctool_path_t candidate = {logical};
    size_t prefix = io->input_prefix.size;
    if (!ctool_path_is_canonical(&candidate))
        return CTOOL_ERR_PATH;
    if (logical.size >= VFS_MAX_PATH - prefix)
        return CTOOL_ERR_LIMIT;
    if (prefix)
        io->sys->memcpy(path, io->input_prefix.data, prefix);
    io->sys->memcpy(path + prefix, logical.data, logical.size);
    path[prefix + logical.size] = '\0';
    return checkout_path(io->sys, path);
}

static ctool_status_t guest_size(void *context, ctool_string_t logical, ctool_u32 *size) {
    cupid_guest_io_t *io = context;
    char path[VFS_MAX_PATH];
    ctool_status_t status = input_path(io, logical, path);
    if (status != CTOOL_OK)
        return status;
    cupid_stat_t information;
    int result = io->sys->vfs_stat(path, &information);
    if (result < 0)
        return file_failure(result);
    if (information.type != VFS_TYPE_FILE)
        return CTOOL_ERR_INPUT;
    *size = information.size;
    return CTOOL_OK;
}

static ctool_status_t guest_read(void *context, ctool_string_t logical, ctool_u8 *bytes,
                                 ctool_u32 size) {
    cupid_guest_io_t *io = context;
    char path[VFS_MAX_PATH];
    ctool_status_t status = input_path(io, logical, path);
    if (status != CTOOL_OK)
        return status;
    int count = io->sys->vfs_read_all(path, bytes, size);
    if (count < 0)
        return file_failure(count);
    return (ctool_u32)count == size ? CTOOL_OK : CTOOL_ERR_IO;
}

static ctool_status_t guest_write(void *context, ctool_string_t path, ctool_bytes_t contents) {
    cupid_guest_io_t *io = context;
    const char *candidate = io->pending_path;
    ctool_u32 prefix = cupid_guest_output_prefix(io->sys, path);
    if (!candidate || prefix == 0u)
        return CTOOL_ERR_PATH;
    if (io->output_extent) {
        if (prefix != sizeof(HOME_PREFIX) - 1u || contents.size > io->output_extent)
            return CTOOL_ERR_LIMIT;
        if (!io->sys->vfs_seek)
            return CTOOL_ERR_UNSUPPORTED;
    }

    char temporary[VFS_MAX_PATH];
    if (prefix == sizeof(TEMP_PREFIX) - 1u) {
        ctool_string_t pending = ctool_string(candidate);
        if (pending.size <= sizeof(HOME_PREFIX) - 1u || pending.size >= sizeof(temporary) ||
            io->sys->strncmp(candidate, HOME_PREFIX, sizeof(HOME_PREFIX) - 1u) != 0)
            return CTOOL_ERR_PATH;
        io->sys->memcpy(temporary, TEMP_PREFIX, sizeof(TEMP_PREFIX) - 1u);
        io->sys->memcpy(temporary + sizeof(TEMP_PREFIX) - 1u, candidate + sizeof(HOME_PREFIX) - 1u,
                        pending.size - (sizeof(HOME_PREFIX) - 1u) + 1u);
        candidate = temporary;
    }
    if (io->sys->strcmp(candidate, path.data) == 0)
        return CTOOL_ERR_INPUT;

    cupid_stat_t pending;
    int status = io->sys->vfs_stat(candidate, &pending);
    if (status != GUEST_ENOENT)
        return file_failure(status);
    cupid_guest_job_drain_cache(io);
    int access = io->prepare_output ? O_RDWR : O_WRONLY;
    int fd = io->sys->vfs_open(candidate, access | O_CREAT | O_TRUNC);
    if (fd < 0)
        return file_failure(fd);

    ctool_u32 written = 0u;
    status = 0;
    while (written < contents.size) {
        ctool_u32 remaining = contents.size - written;
        int count = io->sys->vfs_write(fd, contents.data + written, remaining);
        if (count <= 0 || (ctool_u32)count > remaining) {
            status = count < 0 ? count : -1;
            break;
        }
        written += (ctool_u32)count;
    }
    if (status == 0 && written < io->output_extent) {
        /* HomeFS zeroes newly allocated capacity, including the gap from EOF. */
        int end = (int)(io->output_extent - 1u);
        status = io->sys->vfs_seek(fd, end, SEEK_SET);
        if (status == end) {
            ctool_u8 zero = 0u;
            int count = io->sys->vfs_write(fd, &zero, 1u);
            status = count == 1 ? 0 : count < 0 ? count : -1;
        } else if (status >= 0) {
            status = -1;
        }
    }
    ctool_status_t result = status < 0 ? file_failure(status) : CTOOL_OK;
    if (result == CTOOL_OK && io->prepare_output)
        result = io->prepare_output(io->output_context, fd);
    /* HomeFS flushes the completed file as part of rename. */
    if (result == CTOOL_OK) {
        status = io->sys->vfs_rename(candidate, path.data);
        if (status < 0)
            result = file_failure(status);
    }
    io->sys->vfs_close(fd);
    if (result != CTOOL_OK)
        io->sys->vfs_unlink(candidate);
    return result;
}

static ctool_status_t guest_diagnostic(void *context, ctool_bytes_t text) {
    cupid_guest_io_t *io = context;
    for (ctool_u32 i = 0; i < text.size; i++)
        io->sys->serial_write_char((char)text.data[i]);
    return CTOOL_OK;
}

#define GUEST_CACHE_LIMIT (8u * 1024u * 1024u)

/* Arena rewinds and temporary buffers request the same sizes repeatedly. */
static cupid_guest_cached_allocation_t *guest_cache_slot(cupid_guest_io_t *io, ctool_u32 size) {
    ctool_u32 hash = size ^ (size >> 4u) ^ (size >> 12u);
    return &io->cache[hash & (CUPID_GUEST_CACHE_SLOTS - 1u)];
}

void cupid_guest_job_drain_cache(cupid_guest_io_t *io) {
    for (ctool_u32 i = 0; i < CUPID_GUEST_CACHE_SLOTS; i++) {
        cupid_guest_cached_allocation_t *slot = &io->cache[i];
        if (slot->allocation) {
            io->sys->free(slot->allocation);
            slot->allocation = NULL;
            slot->size = 0u;
        }
    }
    io->cached_bytes = 0u;
}

static void *guest_allocate(void *context, ctool_u32 size) {
    if (size == 0u)
        return NULL;
    cupid_guest_io_t *io = context;
    cupid_guest_cached_allocation_t *slot = guest_cache_slot(io, size);
    if (slot->allocation && slot->size == size) {
        void *allocation = slot->allocation;
        slot->allocation = NULL;
        slot->size = 0u;
        io->cached_bytes -= size;
        return allocation;
    }

    void *allocation = io->sys->malloc(size);
    if (!allocation && io->cached_bytes != 0u) {
        cupid_guest_job_drain_cache(io);
        allocation = io->sys->malloc(size);
    }
    return allocation;
}

static void guest_release(void *context, void *allocation, ctool_u32 size) {
    cupid_guest_io_t *io = context;
    if (!allocation)
        return;
    if (size == 0u || size > GUEST_CACHE_LIMIT) {
        io->sys->free(allocation);
        return;
    }

    cupid_guest_cached_allocation_t *slot = guest_cache_slot(io, size);
    ctool_u32 retained = io->cached_bytes - slot->size;
    if (size > GUEST_CACHE_LIMIT - retained) {
        io->sys->free(allocation);
        return;
    }
    if (slot->allocation)
        io->sys->free(slot->allocation);
    slot->allocation = allocation;
    slot->size = size;
    io->cached_bytes = retained + size;
}

ctool_job_config_t cupid_guest_job_config(cupid_guest_io_t *io) {
    ctool_job_config_t config = {0};
    config.limits = ctool_default_limits();
    config.allocator = (ctool_allocator_t){io, guest_allocate, guest_release};
    config.files = (ctool_file_store_t){io, guest_size, guest_read, guest_write};
    config.diagnostics = (ctool_text_sink_t){io, guest_diagnostic};
    return config;
}
