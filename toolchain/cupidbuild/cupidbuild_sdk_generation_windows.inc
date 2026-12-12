/* The request supplies a reviewed job table and hashes of the four producers.
 * CupidBuild checks the table independently before starting a child. */
#define SDK_WINDOWS_IMPORTS 48u
#define SDK_WINDOWS_IMPORT_BYTES 128u

static const char sdk_windows_magic[] = "CUPWIN1\n";
static const char sdk_windows_job_digest[] = "8d143a78c47f3bd81368ba5ec5421db2af89a426246286f4b9240547fc4c02d5";
static const char *const sdk_windows_tools[] = {
    "cupidc.exe", "cupidasm.exe", "cupidld.exe", "cupiddis.exe",
};
static const char *const sdk_windows_definitions[] = {
    "_WIN32=1", "CUPID_WINDOWS_UTF8=1", "CUPID_WINDOWS_BUILD=1",
    "CUPID_WINDOWS_PUBLICATION=1", "CUPID_WINDOWS_LONG_PATHS=1",
    "CUPIDBUILD_SDK_SEED_PROFILE=1", "CUPID_TOOLCHAIN_MANIFEST_LIVE=1",
    "CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1", "CUPIDBUILD_WINDOWS_GENERATION=1",
};

uint64_t cupid_windows_generation_ticks(void);
void cupid_windows_generation_pause(unsigned int milliseconds);

typedef struct {
    const char *library;
    const char *procedure;
} sdk_windows_import_t;

typedef struct {
    const char *output;
    const char *inputs[SDK_GENERATION_INPUTS];
    sdk_windows_import_t imports[SDK_WINDOWS_IMPORTS];
    uint32_t flags;
    uint32_t input_count;
    uint32_t import_count;
} sdk_windows_job_t;

typedef struct {
    const char *root;
    const char *stage;
    const char *producers;
    const unsigned char *producer_digests;
    sdk_windows_job_t jobs[SDK_GENERATION_JOBS];
    uint32_t phase_counts[SDK_GENERATION_PHASES];
    uint32_t workers;
} sdk_windows_plan_t;

typedef struct {
    cupidbuild_host_transaction_t *transaction;
    const sdk_windows_job_t *job;
    uint64_t deadline;
    unsigned int tool;
} sdk_windows_worker_t;

static int sdk_windows_read_job(error_context_t *error, binary_reader_t *reader,
                                sdk_windows_job_t *job, unsigned int tool) {
    size_t index;
    job->output = sdk_generation_string(error, reader, SDK_GENERATION_NAME_BYTES);
    if (job->output == NULL ||
        !cupid_contract_binary_read_u32(error, reader, &job->flags) ||
        !cupid_contract_binary_read_u32(error, reader, &job->input_count) ||
        job->input_count == 0u || job->input_count > SDK_GENERATION_INPUTS ||
        (tool != GENERATION_LINK && job->input_count != 1u)) {
        return 0;
    }
    for (index = 0u; index < job->input_count; index++) {
        job->inputs[index] = sdk_generation_string(error, reader, SDK_GENERATION_OUTPUT_BYTES);
        if (job->inputs[index] == NULL) {
            return 0;
        }
    }
    if (tool != GENERATION_LINK) {
        return 1;
    }
    if (!cupid_contract_binary_read_u32(error, reader, &job->import_count) ||
        job->import_count == 0u || job->import_count > SDK_WINDOWS_IMPORTS) {
        return 0;
    }
    for (index = 0u; index < job->import_count; index++) {
        sdk_windows_import_t *import = &job->imports[index];
        import->library = sdk_generation_string(error, reader, SDK_GENERATION_NAME_BYTES);
        import->procedure = sdk_generation_string(error, reader, SDK_GENERATION_NAME_BYTES);
        if (import->library == NULL || import->procedure == NULL) {
            return 0;
        }
    }
    return 1;
}

static int sdk_windows_read_plan(sdk_windows_plan_t *plan, const unsigned char *bytes, size_t size) {
    const size_t magic_size = sizeof(sdk_windows_magic) - 1u;
    const size_t header_size = magic_size + sizeof(sdk_windows_tools) / sizeof(char *) * 32u;
    binary_reader_t reader = {bytes, size, header_size};
    error_context_t error = {NULL, 0u, 0};
    unsigned char digest[32];
    size_t phase;
    size_t total = 0u;
    if (size <= header_size || memcmp(bytes, sdk_windows_magic, magic_size) != 0) {
        return 0;
    }
    cupidbuild_host_sha256_bytes(bytes + header_size, size - header_size, digest);
    if (!cupidbuild_digest_matches_hex(digest, sdk_windows_job_digest) ||
        !cupid_contract_binary_read_u32(&error, &reader, &plan->workers) ||
        plan->workers == 0u || plan->workers > CUPIDBUILD_HOST_BATCH_MAX_WORKERS) {
        return 0;
    }
    plan->producer_digests = bytes + magic_size;
    for (phase = 0u; phase < SDK_GENERATION_PHASES; phase++) {
        uint32_t count;
        size_t index;
        if (!cupid_contract_binary_read_u32(&error, &reader, &count) ||
            count == 0u || count > SDK_GENERATION_JOBS - total) {
            return 0;
        }
        plan->phase_counts[phase] = count;
        for (index = total; index < total + count; index++) {
            if (!sdk_windows_read_job(&error, &reader, &plan->jobs[index], sdk_generation_phases[phase])) {
                return 0;
            }
        }
        total += count;
    }
    return reader.position == reader.size;
}

static int sdk_windows_freeze_producer(cupidbuild_host_transaction_t *transaction,
                                       const sdk_windows_plan_t *plan, unsigned int tool,
                                       const char **frozen) {
    char path[CUPIDBUILD_PATH_BYTES];
    cupidbuild_host_snapshot_t snapshot;
    const char *name = sdk_windows_tools[tool];
    if (!sdk_path(path, sizeof(path), plan->producers, name) ||
        !cupidbuild_host_freeze_input(transaction, path, name, frozen, &snapshot)) {
        return 0;
    }
    if (memcmp(snapshot.sha256, plan->producer_digests + tool * 32u, 32u) != 0) {
        fprintf(stderr, "SDK generation: producer digest differs for %s\n", name);
        return 0;
    }
    return 1;
}

static int sdk_windows_arguments(sdk_windows_worker_t *worker, const sdk_windows_plan_t *plan,
                                const char *frozen) {
    const sdk_windows_job_t *job = worker->job;
    const unsigned int tool = worker->tool;
    char output[SDK_GENERATION_OUTPUT_BYTES];
    char inputs[SDK_GENERATION_INPUTS][SDK_GENERATION_OUTPUT_BYTES];
    char imports[SDK_WINDOWS_IMPORTS][SDK_WINDOWS_IMPORT_BYTES];
    const char *arguments[SDK_GENERATION_INPUTS + SDK_WINDOWS_IMPORTS * 2u + 32u];
    size_t count = 0u;
    size_t index;
    output[0] = '/';
    if (!sdk_path(output + 1, sizeof(output) - 1u, plan->stage, job->output)) {
        return 0;
    }
    if (tool == GENERATION_DIS) {
        if (!sdk_generation_is_object(plan->root, output + 1)) {
            return 0;
        }
        arguments[count++] = "--require-known";
        arguments[count++] = "--require-local-targets";
        arguments[count++] = "--require-code-anchors";
        arguments[count++] = output + 1;
    } else if (tool == GENERATION_C) {
        arguments[count++] = "--root";
        arguments[count++] = plan->root;
        for (index = 0u; index < sizeof(sdk_windows_definitions) / sizeof(char *); index++) {
            if ((job->flags & (2u << index)) != 0u) {
                arguments[count++] = "-D";
                arguments[count++] = sdk_windows_definitions[index];
            }
        }
        arguments[count++] = "-c";
        arguments[count++] = job->inputs[0];
        arguments[count++] = "-I";
        arguments[count++] = "/toolchain";
        arguments[count++] = "--include-angle";
        arguments[count++] = "/toolchain/hosted/i386-linux/include";
        if ((job->flags & 1u) != 0u) {
            arguments[count++] = "--gnu";
        }
    } else if (tool == GENERATION_ASM) {
        arguments[count++] = "-f";
        arguments[count++] = "elf32";
        arguments[count++] = job->inputs[0] + 1;
    } else {
        arguments[count++] = "-m";
        arguments[count++] = "i386pe";
        arguments[count++] = "--text-address";
        arguments[count++] = "0x00401000";
        arguments[count++] = "--entry";
        arguments[count++] = "_start";
        for (index = 0u; index < job->import_count; index++) {
            const sdk_windows_import_t *import = &job->imports[index];
            int length = snprintf(imports[index], sizeof(imports[index]), "__imp_%s=%s:%s",
                                  import->procedure, import->library, import->procedure);
            if (length < 0 || (size_t)length >= sizeof(imports[index])) {
                return 0;
            }
            arguments[count++] = "--import";
            arguments[count++] = imports[index];
        }
    }
    if (tool != GENERATION_DIS) {
        arguments[count++] = "-o";
        arguments[count++] = tool == GENERATION_C ? output : output + 1;
    }
    if (tool == GENERATION_LINK) {
        for (index = 0u; index < job->input_count; index++) {
            if (!sdk_path(inputs[index], sizeof(inputs[index]), plan->stage, job->inputs[index])) {
                return 0;
            }
            arguments[count++] = inputs[index];
        }
    }
    arguments[count] = NULL;
    return cupidbuild_host_start_captured(worker->transaction, frozen, arguments);
}

static int sdk_windows_start(sdk_windows_worker_t *worker, const sdk_windows_plan_t *plan,
                             const sdk_windows_job_t *job, unsigned int tool) {
    const char *frozen;
    worker->tool = tool;
    worker->job = job;
    if (!cupidbuild_host_runner_open(plan->root, &worker->transaction) ||
        !sdk_windows_freeze_producer(worker->transaction, plan, tool, &frozen) ||
        !cupidbuild_host_make_input_executable(worker->transaction, frozen) ||
        !sdk_windows_arguments(worker, plan, frozen)) {
        return 0;
    }
    worker->deadline = cupid_windows_generation_ticks() + sdk_generation_deadlines[tool];
    return 1;
}

static int sdk_windows_validate_link(const sdk_windows_plan_t *plan,
                                     const sdk_windows_worker_t *worker) {
    const sdk_windows_job_t *entry = worker->job;
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = NULL;
    ctool_source_t source;
    ctool_pe32_image_t image;
    unsigned char *bytes = NULL;
    char stage_path[SDK_GENERATION_OUTPUT_BYTES];
    char path[CUPIDBUILD_PATH_BYTES];
    const char *frozen;
    size_t size = 0u;
    size_t index;
    int valid = 0;
    if (!sdk_path(stage_path, sizeof(stage_path), plan->stage, entry->output) ||
        !sdk_path(path, sizeof(path), plan->root, stage_path) ||
        !cupidbuild_host_freeze_input(worker->transaction, path, "linked.exe", &frozen, NULL) ||
        ctool_host_adapter_init(&adapter, ".") != CTOOL_OK) {
        return 0;
    }
    config = ctool_host_job_config(&adapter, ctool_default_limits());
    if (ctool_job_open(&config, &job) != CTOOL_OK) {
        return 0;
    }
    bytes = cupidbuild_host_read_frozen_input(worker->transaction, frozen, CUPIDBUILD_TOOL_BYTES, &size);
    if (bytes != NULL) {
        source.path.text = ctool_string(stage_path);
        source.contents = ctool_bytes(bytes, (ctool_u32)size);
        valid = ctool_pe32_read(job, &source, &image) == CTOOL_OK &&
                image.entry_point == 0x00401000u && image.import_count == entry->import_count;
        for (index = 0u; valid && index < entry->import_count; index++) {
            valid = cupidbuild_string_equals(image.imports[index].library_name, entry->imports[index].library) &&
                    cupidbuild_string_equals(image.imports[index].procedure_name, entry->imports[index].procedure);
        }
    }
    ctool_job_close(job);
    free(bytes);
    return valid;
}

static int sdk_windows_run_phase(const sdk_windows_plan_t *plan, size_t first,
                                 size_t count, unsigned int tool) {
    sdk_windows_worker_t workers[CUPIDBUILD_HOST_BATCH_MAX_WORKERS] = {0};
    const unsigned int limit = tool == GENERATION_C ? plan->workers : 1u;
    size_t next = 0u;
    size_t done = 0u;
    unsigned int index;
    int ok = 0;
    while (done < count) {
        int progress = 0;
        for (index = 0u; index < limit; index++) {
            sdk_windows_worker_t *worker = &workers[index];
            if (worker->transaction != NULL) {
                const unsigned int completed_tool = worker->tool;
                int status;
                if (!cupidbuild_host_poll_captured(worker->transaction, &status)) {
                    if (cupid_windows_generation_ticks() < worker->deadline) {
                        continue;
                    }
                    status = cupidbuild_host_wait_captured(worker->transaction, 0u);
                }
                if (status != 0 || !cupidbuild_host_captured_is_clean(worker->transaction)) {
                    (void)cupidbuild_host_forward_captured(worker->transaction);
                    goto failed;
                }
                if (completed_tool == GENERATION_LINK && !sdk_windows_validate_link(plan, worker)) {
                    fprintf(stderr, "SDK generation: invalid PE image %s\n", worker->job->output);
                    goto failed;
                }
                ok = cupidbuild_host_transaction_close(worker->transaction);
                worker->transaction = NULL;
                if (!ok) {
                    goto failed;
                }
                if (completed_tool == GENERATION_C || completed_tool == GENERATION_ASM) {
                    if (!sdk_windows_start(worker, plan, worker->job, GENERATION_DIS)) {
                        goto failed;
                    }
                } else {
                    done++;
                }
                progress = 1;
            }
            if (worker->transaction == NULL && next < count) {
                if (!sdk_windows_start(worker, plan, &plan->jobs[first + next++], tool)) {
                    goto failed;
                }
                progress = 1;
            }
        }
        if (!progress) {
            cupid_windows_generation_pause(5u);
        }
    }
    return 1;
failed:
    fprintf(stderr, "SDK generation: could not build %s: %s\n", workers[index].job->output,
            cupidbuild_host_error(workers[index].transaction));
    for (index = 0u; index < limit; index++) {
        (void)cupidbuild_host_transaction_close(workers[index].transaction);
    }
    return 0;
}

static int sdk_windows_generation(const char *root, const char *producers, const char *stage,
                                  const char *request, const char *digest) {
    sdk_windows_plan_t *plan = (sdk_windows_plan_t *)calloc(1u, sizeof(*plan));
    cupidbuild_host_transaction_t *transaction = NULL;
    cupidbuild_host_snapshot_t snapshot;
    unsigned char *bytes = NULL;
    size_t size = 0u;
    size_t first = 0u;
    size_t phase;
    unsigned int tool;
    const char *frozen;
    char path[CUPIDBUILD_PATH_BYTES];
    int ok = 0;
    if (plan == NULL || !sdk_relative_path_valid(stage) || strchr(stage, '/') != NULL ||
        !sdk_relative_path_valid(request) || !sdk_path(path, sizeof(path), root, request) ||
        !cupidbuild_host_runner_open(root, &transaction) ||
        !cupidbuild_host_freeze_input(transaction, path, "generation.plan", &frozen, &snapshot) ||
        strlen(digest) != 64u || !cupidbuild_digest_matches_hex(snapshot.sha256, digest) ||
        (bytes = cupidbuild_host_read_frozen_input(transaction, frozen,
                                                  SDK_GENERATION_REQUEST_BYTES, &size)) == NULL ||
        !sdk_windows_read_plan(plan, bytes, size)) {
        fprintf(stderr, "SDK generation: invalid frozen Windows build request\n");
        goto done;
    }
    plan->root = root;
    plan->stage = stage;
    plan->producers = producers;
    for (tool = 0u; tool < sizeof(sdk_windows_tools) / sizeof(char *); tool++) {
        if (!sdk_windows_freeze_producer(transaction, plan, tool, &frozen)) {
            goto done;
        }
    }
    for (phase = 0u; phase < SDK_GENERATION_PHASES; phase++) {
        if (!sdk_windows_run_phase(plan, first, plan->phase_counts[phase], sdk_generation_phases[phase])) {
            goto done;
        }
        first += plan->phase_counts[phase];
    }
    ok = cupidbuild_host_require_frozen_inputs(transaction);
done:
    free(bytes);
    free(plan);
    return cupidbuild_host_transaction_close(transaction) && ok;
}
