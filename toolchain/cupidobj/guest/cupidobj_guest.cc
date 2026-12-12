/**
 * @file cupidobj_guest.cc
 * @brief Extract a flat image or wrap guest assets in object files.
 *
 * Build symbols from logical paths or an explicit read-only stem.
 * JPEG jobs check both the stream and the wrapped bytes. Jobs can
 * publish separate objects or collect a set in one ISO.
 */

#include "cupidobj.h"
#include "shared/guest/guest_build.h"

#define CUPIDBUILD_JPEG_GUEST
#include "cupidbuild_jpeg.h"
#undef CUPIDBUILD_JPEG_GUEST

#define OBJECT_JOB "/home/cupidobj.job"
#define OBJECT_PENDING "/home/.cupidobj-pending.bin"
#define OBJECT_SOURCE_BYTES (16u * 1024u * 1024u)
#define OBJECT_ARENA_BYTES (64u * 1024u * 1024u)
#define OBJECT_JOB_BYTES (CUPID_GUEST_PATH_BYTES(3u) + sizeof("wrap-readonly\n"))
#define OBJECT_SYMBOL_BYTES (VFS_MAX_PATH + sizeof("_binary__start"))
#define OBJECT_BUNDLE_LIMIT 256u
#define OBJECT_BUNDLE_BYTES (OBJECT_BUNDLE_LIMIT * OBJECT_JOB_BYTES)
#define ASSET_LIST_BYTES (CUPID_GUEST_OBJECT_LIST_BYTES + VFS_MAX_PATH + sizeof("wrap-text\n"))

typedef struct {
    ctool_invocation_request_t invocation;
    ctool_obj_operation_t operation;
    ctool_string_t identity;
    ctool_bool readonly;
} guest_object_job_t;

static int ascii_alnum(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
}

static int read_symbol_stem(const char *stem, ctool_string_t *identity) {
    ctool_string_t name = ctool_string(stem);
    if (name.size == 0u || name.size >= VFS_MAX_PATH || (stem[0] >= '0' && stem[0] <= '9'))
        return 0;
    for (ctool_u32 i = 0; i < name.size; i++) {
        if (!ascii_alnum(stem[i]) && stem[i] != '_')
            return 0;
    }
    *identity = name;
    return 1;
}

static int read_asset_mode(const char *mode, guest_object_job_t *job) {
    if (strcmp(mode, "wrap-readonly") == 0) {
        job->operation = CTOOL_OBJ_WRAP_BINARY;
        job->readonly = CTOOL_TRUE;
    } else if (strcmp(mode, "wrap") == 0)
        job->operation = CTOOL_OBJ_WRAP_BINARY;
    else if (strcmp(mode, "wrap-text") == 0)
        job->operation = CTOOL_OBJ_WRAP_TEXT;
    else if (strcmp(mode, "wrap-jpeg") == 0)
        job->operation = CTOOL_OBJ_WRAP_JPEG;
    else
        return 0;
    return 1;
}

static int read_asset(const char *mode, const char *logical, guest_object_job_t *job) {
    if (!read_asset_mode(mode, job))
        return 0;
    if (job->readonly)
        return read_symbol_stem(logical, &job->identity);
    ctool_path_t identity = {ctool_string(logical)};
    if (identity.text.size <= 1u || identity.text.size >= VFS_MAX_PATH ||
        !ctool_path_is_canonical(&identity))
        return 0;
    job->identity = (ctool_string_t){identity.text.data + 1u, identity.text.size - 1u};
    return 1;
}

static int read_object_job(cupid_syscall_table_t *sys, const cupid_guest_request_t *request,
                           char *file, guest_object_job_t *job) {
    int size = cupid_guest_read_request(sys, request, file, OBJECT_JOB_BYTES);
    if (size < 1 || (ctool_u32)size >= OBJECT_JOB_BYTES)
        return 0;

    char *cursor = file;
    char *end = file + size;
    ctool_path_t paths[2];
    if (!cupid_guest_read_path_lines(sys, &cursor, end, paths, 2u) ||
        strcmp(paths[1].text.data, OBJECT_PENDING) == 0)
        return 0;
    job->invocation = (ctool_invocation_request_t){paths[0].text, paths[1].text};
    job->operation = CTOOL_OBJ_EXTRACT_FLAT;
    if (cursor == end)
        return 1;

    char *mode = cupid_guest_next_job_line(&cursor, end);
    if (!mode)
        return 0;
    if (strcmp(mode, "wrap-bundle") == 0) {
        job->operation = CTOOL_OBJ_BUILD_ISO_FIXTURE;
        return cursor == end;
    }
    char *logical = cupid_guest_next_job_line(&cursor, end);
    return logical && cursor == end && read_asset(mode, logical, job);
}

static ctool_string_t asset_symbol(char *output, const guest_object_job_t *job, const char *suffix) {
    const char prefix[] = "_binary_";
    ctool_u32 length = 0u;
    if (!job->readonly) {
        length = sizeof(prefix) - 1u;
        memcpy(output, prefix, length);
    }
    for (ctool_u32 i = 0; i < job->identity.size; i++) {
        char ch = job->identity.data[i];
        output[length++] = ascii_alnum(ch) ? ch : '_';
    }
    memcpy(output + length, suffix, strlen(suffix) + 1u);
    return ctool_string(output);
}

static ctool_status_t wrap_asset(ctool_job_t *ctool, const ctool_source_t *input,
                                 ctool_buffer_t *output, const guest_object_job_t *job) {
    ctool_obj_request_t request = {
        .operation = job->operation, .input = input
    };
    char start[OBJECT_SYMBOL_BYTES];
    char end[OBJECT_SYMBOL_BYTES];
    char size[OBJECT_SYMBOL_BYTES];
    request.as.wrap_binary = (ctool_obj_wrap_binary_request_t){
        .section_name = ctool_string(job->readonly ? ".rodata" : ".data"),
        .section_flags = CTOOL_ELF32_SHF_ALLOC | (job->readonly ? 0u : CTOOL_ELF32_SHF_WRITE),
        .section_alignment = 1u,
        .start_symbol = asset_symbol(start, job, "_start"),
        .end_symbol = asset_symbol(end, job, "_end"),
        .size_symbol = asset_symbol(size, job, "_size")
    };
    ctool_obj_result_t result = {0};
    ctool_status_t status = ctool_obj_transform(ctool, &request, output, &result);
    if (status != CTOOL_OK || job->operation != CTOOL_OBJ_WRAP_JPEG)
        return status;

    char reason[160];
    if (!cupidbuild_jpeg_validate_object(ctool, ctool_buffer_view(output), input->contents, job->identity)) {
        const ctool_diagnostic_t diagnostic = {CTOOL_DIAG_ERROR, CTOOL_OBJ_DIAG_INVALID_INPUT,
            input->path.text, 0u, 0u, ctool_string("JPEG object does not match the source payload and symbols")};
        ctool_job_emit(ctool, &diagnostic);
        return CTOOL_ERR_INPUT;
    }
    if (!cupidbuild_jpeg_validate_stream(input->contents.data, input->contents.size, reason, sizeof(reason))) {
        const ctool_diagnostic_t diagnostic = {CTOOL_DIAG_ERROR, CTOOL_OBJ_DIAG_INVALID_INPUT,
            input->path.text, 0u, 0u, ctool_string(reason)};
        ctool_job_emit(ctool, &diagnostic);
        return CTOOL_ERR_INPUT;
    }
    return CTOOL_OK;
}

static int read_bundle_member(char **cursor, char *end, ctool_path_t *input,
                              ctool_path_t *member, guest_object_job_t *asset) {
    char *source = cupid_guest_next_job_line(cursor, end);
    char *name = cupid_guest_next_job_line(cursor, end);
    char *mode = cupid_guest_next_job_line(cursor, end);
    char *identity = cupid_guest_next_job_line(cursor, end);
    if (!source || !name || !mode || !identity)
        return 0;
    input->text = ctool_string(source);
    member->text = ctool_string(name);
    return input->text.size < VFS_MAX_PATH && ctool_path_is_canonical(input) &&
           member->text.size > 1u && member->text.size < VFS_MAX_PATH &&
           ctool_path_is_canonical(member) && read_asset(mode, identity, asset);
}

static ctool_status_t build_asset_bundle(ctool_invocation_t *invocation) {
    ctool_bytes_t manifest = invocation->input->contents;
    if (manifest.size == 0u)
        return CTOOL_ERR_INPUT;
    if (manifest.size > OBJECT_BUNDLE_BYTES)
        return CTOOL_ERR_LIMIT;
    ctool_job_t *job = invocation->job;
    ctool_arena_t *arena = ctool_job_arena(job);
    char *text = NULL;
    ctool_status_t status = ctool_arena_alloc(arena, manifest.size + 1u, 1u, (void **)&text);
    if (status != CTOOL_OK)
        return status;
    memcpy(text, manifest.data, manifest.size);
    char *cursor = text;
    char *end = text + manifest.size;

    ctool_buffer_t *buffer = NULL;
    status = ctool_job_open_buffer(job, 4096u, ctool_job_limits(job)->output_bytes, &buffer);
    if (status != CTOOL_OK)
        return status;
    ctool_source_t objects[OBJECT_BUNDLE_LIMIT];
    ctool_obj_iso_fixture_entry_t entries[OBJECT_BUNDLE_LIMIT];
    ctool_u32 count = 0u;
    while (cursor < end && status == CTOOL_OK) {
        if (count == OBJECT_BUNDLE_LIMIT) {
            status = CTOOL_ERR_LIMIT;
            break;
        }
        ctool_path_t input;
        ctool_path_t member;
        guest_object_job_t asset = {0};
        if (!read_bundle_member(&cursor, end, &input, &member, &asset)) {
            status = CTOOL_ERR_INPUT;
            break;
        }
        ctool_source_t source;
        status = ctool_job_load_source(job, &input, &source);
        if (status == CTOOL_OK)
            status = wrap_asset(job, &source, buffer, &asset);
        if (status == CTOOL_OK) {
            objects[count].path = member;
            status = ctool_arena_copy_bytes(arena, ctool_buffer_view(buffer), &objects[count].contents);
            entries[count] = (ctool_obj_iso_fixture_entry_t){
                {member.text.data + 1u, member.text.size - 1u}, CTOOL_OBJ_ISO_FIXTURE_FILE, &objects[count]
            };
            count++;
        }
        ctool_buffer_clear(buffer);
    }
    for (ctool_u32 i = 0; i < count && status == CTOOL_OK; i++) {
        ctool_string_t name = entries[i].path;
        status = ctool_buffer_append(buffer, ctool_bytes(name.data, name.size));
        if (status == CTOOL_OK)
            status = ctool_buffer_append(buffer, ctool_bytes("\n", 1u));
    }
    if (status == CTOOL_OK) {
        ctool_source_t inventory = {invocation->input->path, ctool_buffer_view(buffer)};
        const ctool_obj_request_t request = {
            .operation = CTOOL_OBJ_BUILD_ISO_FIXTURE, .input = &inventory,
            .as = {.iso_fixture = {entries, count}}
        };
        ctool_obj_result_t result = {0};
        status = ctool_obj_transform(job, &request, invocation->output, &result);
    }
    ctool_buffer_close(buffer);
    return status;
}

static ctool_status_t build_object(ctool_invocation_t *invocation, void *context) {
    const guest_object_job_t *job = context;
    if (job->operation == CTOOL_OBJ_BUILD_ISO_FIXTURE)
        return build_asset_bundle(invocation);
    if (job->operation != CTOOL_OBJ_EXTRACT_FLAT) {
        return wrap_asset(invocation->job, invocation->input, invocation->output, job);
    }
    const ctool_obj_request_t request = {.operation = CTOOL_OBJ_EXTRACT_FLAT, .input = invocation->input};
    ctool_obj_result_t result = {0};
    return ctool_obj_transform(invocation->job, &request, invocation->output, &result);
}

static ctool_status_t publish_object(cupid_syscall_table_t *sys, guest_object_job_t *job,
                                      const char *input_prefix) {
    cupid_guest_io_t io = {
        .sys = sys, .input_prefix = ctool_string(input_prefix), .pending_path = OBJECT_PENDING
    };
    ctool_job_config_t config = cupid_guest_job_config(&io);
    config.limits.source_bytes = OBJECT_SOURCE_BYTES;
    config.limits.arena_bytes = OBJECT_ARENA_BYTES;
    ctool_invocation_result_t result = {0};
    ctool_status_t status = ctool_invoke(&config, &job->invocation, build_object, job, &result);
    cupid_guest_job_drain_cache(&io);
    if (status == CTOOL_OK && !result.output_committed)
        status = CTOOL_ERR_IO;
    if (status == CTOOL_OK) {
        sys->serial_write_string("[cupidobj-guest] wrote ");
        sys->serial_write_string(job->invocation.output_path.data);
    } else {
        const char *operation = job->operation == CTOOL_OBJ_EXTRACT_FLAT ? "flatten" :
                                job->operation == CTOOL_OBJ_BUILD_ISO_FIXTURE ? "bundle" : "wrap";
        sys->serial_write_string("[cupidobj-guest] ");
        sys->serial_write_string(operation);
        sys->serial_write_string(" failed: ");
        sys->serial_write_string(ctool_status_name(status));
    }
    sys->serial_write_string("\n");
    return status;
}

ctool_status_t cupid_guest_object_job(cupid_syscall_table_t *sys, const cupid_guest_request_t *input) {
    if (!sys || sys->version != CUPID_SYSCALL_VERSION || sys->table_size < sizeof(*sys))
        return CTOOL_ERR_INVALID_ARGUMENT;
    cupid_init(sys);
    char file[OBJECT_JOB_BYTES];
    guest_object_job_t job = {0};
    if (read_object_job(sys, input, file, &job))
        return publish_object(sys, &job, "");
    sys->serial_write_string("[cupidobj-guest] invalid request file: ");
    sys->serial_write_string(input->path);
    sys->serial_write_string("\n");
    return CTOOL_ERR_INPUT;
}

static ctool_u32 read_asset_list(cupid_syscall_table_t *sys, const cupid_guest_request_t *input,
                                char *file, guest_object_job_t *job, const char **root,
                                ctool_invocation_request_t *items) {
    int size = cupid_guest_read_request(sys, input, file, ASSET_LIST_BYTES);
    if (size <= 0 || (ctool_u32)size >= ASSET_LIST_BYTES)
        return 0u;
    char *cursor = file;
    char *end = file + size;
    char *mode = cupid_guest_next_job_line(&cursor, end);
    char *directory = cupid_guest_next_job_line(&cursor, end);
    if (!mode || !directory || !read_asset_mode(mode, job) || job->readonly)
        return 0u;
    ctool_path_t path = {ctool_string(directory)};
    if (path.text.size >= VFS_MAX_PATH || !ctool_path_is_canonical(&path))
        return 0u;
    ctool_u32 prefix_size = path.text.size == 1u ? 0u : path.text.size;
    *root = prefix_size ? directory : "";
    ctool_u32 count = cupid_guest_read_object_list(sys, cursor, end, NULL, NULL, NULL, items);
    for (ctool_u32 i = 0; i < count; i++) {
        if (items[i].input_path.size + prefix_size >= VFS_MAX_PATH)
            return 0u;
    }
    return count;
}

ctool_status_t cupid_guest_asset_list(cupid_syscall_table_t *sys, const cupid_guest_request_t *input) {
    cupid_init(sys);
    char *file = sys->malloc(ASSET_LIST_BYTES);
    if (!file)
        return CTOOL_ERR_NO_MEMORY;
    guest_object_job_t job = {0};
    ctool_invocation_request_t items[CUPID_GUEST_OBJECT_LIST_LIMIT];
    const char *root = NULL;
    ctool_u32 count = read_asset_list(sys, input, file, &job, &root, items);
    ctool_status_t status = count ? CTOOL_OK : CTOOL_ERR_INPUT;
    if (status != CTOOL_OK)
        sys->serial_write_string("[cupidobj-guest] invalid asset list\n");
    for (ctool_u32 i = 0; status == CTOOL_OK && i < count; i++) {
        job.invocation = items[i];
        ctool_string_t path = job.invocation.input_path;
        /* Match CupidObj --identity for installed programs and browser fragments. */
        ctool_u32 skip = 1u;
        if (job.operation == CTOOL_OBJ_WRAP_TEXT && path.size > sizeof("/src/apps/bin/") - 1u &&
            strncmp(path.data, "/src/apps/bin/", sizeof("/src/apps/bin/") - 1u) == 0)
            skip = sizeof("/src/apps/") - 1u;
        job.identity = (ctool_string_t){path.data + skip, path.size - skip};
        status = publish_object(sys, &job, root);
        if (status != CTOOL_OK) {
            sys->serial_write_string("[cupidobj-guest] list stopped at ");
            sys->serial_write_string(path.data);
            sys->serial_write_string("\n");
        }
    }
    sys->free(file);
    return status;
}

void cupidobj_guest_run(cupid_syscall_table_t *sys) {
    cupid_guest_object_job(sys, &(cupid_guest_request_t){.path = OBJECT_JOB});
}
