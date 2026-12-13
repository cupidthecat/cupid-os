/**
 * @file cupidc.cc
 * @brief Run the shell compiler and keep the interactive session alive.
 *
 * The driver loads and expands source, allocates compiler buffers and
 * runs JIT code, writes an ELF file or prints disassembly. The REPL
 * keeps committed symbols and code across input lines.
 */

#include "cupidc.h"
#include "kernel.h"
#include "memory.h"
#include "serial.h"
#include "shell.h"
#include "string.h"
#include "timer.h"
#include "vfs.h"
#include "vfs_helpers.h"

static repl_state_t repl_state = {0};

/* Source File / Preprocessor Helpers */

static void *cc_allocate_scratch(size_t bytes) {
    return kmalloc(bytes);
}

static char *cc_read_source(const char *path, int allow_empty) {
    vfs_stat_t st;
    if (vfs_stat(path, &st) < 0) {
        print("CupidC: cannot stat ");
        print(path);
        print("\n");
        return NULL;
    }

    uint32_t size = st.size;
    if ((!allow_empty && size == 0) || size > 256 * 1024) {
        print("CupidC: file too large or empty\n");
        return NULL;
    }

    char *source = kmalloc(size + 1);
    if (!source) {
        print("CupidC: out of memory\n");
        return NULL;
    }

    if (vfs_read_all(path, source, size) != (int)size) {
        kfree(source);
        print("CupidC: could not read complete source\n");
        return NULL;
    }
    source[size] = '\0';
    if (strlen(source) != size) {
        kfree(source);
        print("CupidC: source contains a null byte\n");
        return NULL;
    }
    return source;
}

static char *cc_preprocess_source(const char *path, int jit_mode) {
    cc_source_io_t io;
    io.read = cc_read_source;
    io.allocate = cc_allocate_scratch;
    io.release = kfree;
    int exe_skipped = 0;
    char *out = kmalloc(CC_PP_MAX_OUTPUT);
    if (!out) {
        print("CupidC: out of memory for preprocessor\n");
        return NULL;
    }

    const char *error = cc_expand_source(&io, path, jit_mode, out, &exe_skipped);
    if (error) {
        print("CupidC preprocess error: ");
        print(error);
        print("\n");
        kfree(out);
        return NULL;
    }
    if (exe_skipped)
        print("CupidC: warning: #exe blocks skipped in AOT mode\n");
    return out;
}

/* Compiler State Initialization */

_Static_assert(CC_JIT_CODE_BASE == CUPIDC_JIT_ARENA_START &&
                   CC_JIT_CODE_BASE + CC_MAX_CODE == CC_JIT_DATA_BASE &&
                   CC_JIT_DATA_BASE + CC_MAX_DATA == CUPIDC_JIT_ARENA_END,
               "CupidC JIT buffers must fill their reserved arena");
_Static_assert(CC_AOT_CODE_BASE == CUPIDC_EXEC_ARENA_START &&
                   CC_AOT_CODE_BASE + CC_MAX_CODE == CC_AOT_DATA_BASE &&
                   CC_AOT_DATA_BASE + CC_MAX_DATA == CUPIDC_EXEC_ARENA_END,
               "CupidC ELF buffers must fill the saved image arena");

static void cc_cleanup_state(cc_state_t *cc) {
    if (cc->code)
        kfree(cc->code);
    if (cc->data)
        kfree(cc->data);
    cc->code = NULL;
    cc->data = NULL;
}

static int cc_init_state(cc_state_t *cc, int jit_mode) {
    memset(cc, 0, sizeof(*cc));

    cc->jit_mode = jit_mode;
    cc->error = 0;
    cc->has_entry = 0;
    cc->patch_count = 0;
    cc->control_depth = 0;
    cc->statement_depth = 0;
    cc->allocate_scratch = cc_allocate_scratch;
    cc->release_scratch = kfree;
    cc->local_offset = 0;

    /* Allocate code and data buffers */
    cc->code = kmalloc(CC_MAX_CODE);
    cc->data = kmalloc(CC_MAX_DATA);

    if (!cc->code || !cc->data) {
        cc_cleanup_state(cc);
        print("CupidC: out of memory for compiler buffers\n");
        return -1;
    }

    memset(cc->code, 0, CC_MAX_CODE);
    memset(cc->data, 0, CC_MAX_DATA);

    cc->code_pos = 0;
    cc->data_pos = 0;

    if (jit_mode) {
        /* JIT: code will be copied to executable region before running */
        cc->code_base = CC_JIT_CODE_BASE;
        cc->data_base = CC_JIT_DATA_BASE;
    } else {
        /* AOT: separate code and data regions so addresses are correct */
        cc->code_base = CC_AOT_CODE_BASE;
        cc->data_base = CC_AOT_DATA_BASE;
    }

    /* Initialize symbol table */
    cc_sym_init(cc);
    cc->struct_count = 0;

    if (!cc_register_kernel_bindings(cc)) {
        print(cc->error_msg);
        cc_cleanup_state(cc);
        return -1;
    }
    return 0;
}

static void repl_free_state(void) {
    if (repl_state.cc) {
        cc_cleanup_state(repl_state.cc);
        kfree(repl_state.cc);
        repl_state.cc = NULL;
    }
    repl_state.active = 0;
    repl_state.last_answer_valid = 0;
    repl_state.last_answer = 0;
    repl_state.last_eval_ms = 0;
    repl_state.last_result_is_void = 0;
    repl_state.new_answer = 0;
    repl_state.code_committed = 0;
    repl_state.data_committed = 0;
    repl_state.sym_committed = 0;
    repl_state.struct_committed = 0;
    repl_state.typedef_committed = 0;
    repl_state.patch_committed = 0;
    repl_state.stmt_count = 0;
}

static void repl_store_ans_value(int32_t value) {
    cc_symbol_t *ans_sym;
    uint32_t addr_off;
    uint32_t uvalue;

    if (!repl_state.cc)
        return;

    ans_sym = cc_sym_find(repl_state.cc, "ans");
    if (!ans_sym || ans_sym->kind != SYM_GLOBAL)
        return;

    addr_off = ans_sym->address - repl_state.cc->data_base;
    if (addr_off + 4 > CC_MAX_DATA)
        return;

    uvalue = (uint32_t)value;
    repl_state.cc->data[addr_off] = (uint8_t)(uvalue & 0xFF);
    repl_state.cc->data[addr_off + 1] = (uint8_t)((uvalue >> 8) & 0xFF);
    repl_state.cc->data[addr_off + 2] = (uint8_t)((uvalue >> 16) & 0xFF);
    repl_state.cc->data[addr_off + 3] = (uint8_t)((uvalue >> 24) & 0xFF);
}

static int repl_bootstrap(void) {
    cc_symbol_t *ans_sym;

    if (repl_state.active && repl_state.cc)
        return 0;

    if (repl_state.cc)
        repl_free_state();

    repl_state.cc = kmalloc(sizeof(cc_state_t));
    if (!repl_state.cc) {
        print("CupidC REPL: out of memory for compiler state\n");
        return -1;
    }

    if (cc_init_state(repl_state.cc, 1) < 0) {
        kfree(repl_state.cc);
        repl_state.cc = NULL;
        return -1;
    }

    ans_sym = cc_sym_add(repl_state.cc, "ans", SYM_GLOBAL, TYPE_INT);
    if (!ans_sym || repl_state.cc->data_pos + 4 > CC_MAX_DATA) {
        print("CupidC REPL: failed to initialize ans\n");
        repl_free_state();
        return -1;
    }
    ans_sym->address = repl_state.cc->data_base + repl_state.cc->data_pos;
    memset(repl_state.cc->data + repl_state.cc->data_pos, 0, 4);
    repl_state.cc->data_pos += 4;

    repl_state.code_committed = repl_state.cc->code_pos;
    repl_state.data_committed = repl_state.cc->data_pos;
    repl_state.sym_committed = repl_state.cc->sym_count;
    cc_repl_checkpoint_structs(&repl_state);
    repl_state.typedef_committed = repl_state.cc->typedef_count;
    repl_state.raw_function_pointer_signature_committed =
        repl_state.cc->raw_function_pointer_signature_count;
    repl_state.patch_committed = repl_state.cc->patch_count;
    repl_state.last_answer_valid = 0;
    repl_state.last_answer = 0;
    repl_state.last_eval_ms = 0;
    repl_state.last_result_is_void = 0;
    repl_state.new_answer = 0;
    repl_state.active = 1;
    repl_state.stmt_count = 0;
    repl_store_ans_value(0);
    return 0;
}

static void repl_restore_committed_state(void) {
    if (!repl_state.cc)
        return;

    repl_state.cc->code_pos = repl_state.code_committed;
    repl_state.cc->data_pos = repl_state.data_committed;
    repl_state.cc->sym_count = repl_state.sym_committed;
    cc_repl_restore_structs(&repl_state);
    repl_state.cc->typedef_count = repl_state.typedef_committed;
    repl_state.cc->raw_function_pointer_signature_count =
        repl_state.raw_function_pointer_signature_committed;
    repl_state.cc->patch_count = repl_state.patch_committed;
    repl_state.cc->has_entry = 0;
    repl_state.cc->entry_offset = 0;
    repl_state.cc->local_offset = 0;
    repl_state.cc->max_local_offset = 0;
    repl_state.cc->param_count = 0;
    repl_state.cc->control_depth = 0;
    repl_state.cc->statement_depth = 0;
    repl_state.cc->error = 0;
    repl_state.cc->error_msg[0] = '\0';
}

static void repl_commit_state(void) {
    if (!repl_state.cc)
        return;

    repl_state.code_committed = repl_state.cc->code_pos;
    repl_state.data_committed = repl_state.cc->data_pos;
    repl_state.sym_committed = repl_state.cc->sym_count;
    cc_repl_checkpoint_structs(&repl_state);
    repl_state.typedef_committed = repl_state.cc->typedef_count;
    repl_state.raw_function_pointer_signature_committed =
        repl_state.cc->raw_function_pointer_signature_count;
    repl_state.patch_committed = repl_state.cc->patch_count;
}

static int repl_has_unresolved_new_patches(cc_state_t *cc, int patch_start) {
    int i;

    if (!cc)
        return 0;

    for (i = patch_start; i < cc->patch_count; i++) {
        cc_patch_t *p = &cc->patches[i];
        cc_symbol_t *sym = cc_sym_find(cc, p->name);
        if (!sym)
            return 1;
        if (sym->kind == SYM_FUNC && sym->is_defined)
            continue;
        if (sym->kind == SYM_KERNEL)
            continue;
        return 1;
    }

    return 0;
}

static int repl_copy_source(const char *line, char **out_src) {
    size_t len = strlen(line);
    size_t out_len = len + 1u;
    char *src = kmalloc(out_len);
    if (!src)
        return -1;

    memcpy(src, line, len);
    src[len] = '\0';
    *out_src = src;
    return 0;
}

void repl_init(void) {
    (void)repl_bootstrap();
}

void repl_reset(void) {
    repl_free_state();
    (void)repl_bootstrap();
}

int repl_consume_prompt_result(int32_t *value, int *has_value, uint32_t *elapsed_ms) {
    if (!repl_state.new_answer)
        return 0;

    if (value)
        *value = repl_state.last_answer;
    if (has_value)
        *has_value = repl_state.last_answer_valid && !repl_state.last_result_is_void;
    if (elapsed_ms)
        *elapsed_ms = repl_state.last_eval_ms;
    repl_state.new_answer = 0;
    return 1;
}

int repl_eval(const char *line) {
    uint32_t snapshot_last_eval_ms = repl_state.last_eval_ms;
    int snapshot_last_result_is_void = repl_state.last_result_is_void;
    int snapshot_new_answer = repl_state.new_answer;

    if (!line || line[0] == '\0')
        return -1;

    if (repl_bootstrap() < 0)
        return -1;

    char *source = NULL;
    if (repl_copy_source(line, &source) < 0)
        return -1;

    cc_state_t *cc = repl_state.cc;
    uint32_t snapshot_code = repl_state.code_committed;
    uint32_t snapshot_data = repl_state.data_committed;
    int snapshot_sym = repl_state.sym_committed;
    int snapshot_struct = repl_state.struct_committed;
    int snapshot_typedef = repl_state.typedef_committed;
    int snapshot_raw_function_pointer_signature =
        repl_state.raw_function_pointer_signature_committed;
    int snapshot_patch = repl_state.patch_committed;
    int snapshot_last_answer = repl_state.last_answer;
    int snapshot_last_answer_valid = repl_state.last_answer_valid;

    cc->error = 0;
    cc->error_msg[0] = '\0';
    cc->has_entry = 0;
    cc->entry_offset = 0;
    cc->local_offset = 0;
    cc->max_local_offset = 0;
    cc->param_count = 0;
    cc->control_depth = 0;
    cc->statement_depth = 0;

    cc_lex_init(cc, source);
    int is_expr = 0;
    cc_parse_repl_line(cc, &is_expr);

    if (cc->error) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (!cc->has_entry) {
        repl_commit_state();
        kfree(source);
        return 0;
    }

    if (repl_has_unresolved_new_patches(cc, snapshot_patch)) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (cc->code_pos > CC_MAX_CODE || cc->data_pos > CC_MAX_DATA) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    if (!shell_jit_program_start("repl")) {
        repl_state.code_committed = snapshot_code;
        repl_state.data_committed = snapshot_data;
        repl_state.sym_committed = snapshot_sym;
        repl_state.struct_committed = snapshot_struct;
        repl_state.typedef_committed = snapshot_typedef;
        repl_state.raw_function_pointer_signature_committed =
            snapshot_raw_function_pointer_signature;
        repl_state.patch_committed = snapshot_patch;
        repl_state.last_answer = snapshot_last_answer;
        repl_state.last_answer_valid = snapshot_last_answer_valid;
        repl_state.last_eval_ms = snapshot_last_eval_ms;
        repl_state.last_result_is_void = snapshot_last_result_is_void;
        repl_state.new_answer = snapshot_new_answer;
        repl_restore_committed_state();
        kfree(source);
        return -1;
    }

    memcpy((void *)CC_JIT_CODE_BASE, cc->code, cc->code_pos);
    memcpy((void *)CC_JIT_DATA_BASE, cc->data, cc->data_pos);

    {
        uint32_t entry_addr = CC_JIT_CODE_BASE + cc->entry_offset;
        int32_t (*entry_fn)(void);
        uint32_t start_ms;
        uint32_t end_ms;
        memcpy(&entry_fn, &entry_addr, sizeof(entry_fn));
        start_ms = timer_get_uptime_ms();
        int32_t result = entry_fn();
        end_ms = timer_get_uptime_ms();
        shell_jit_program_end();

        if (is_expr) {
            repl_state.last_answer = result;
            repl_state.last_answer_valid = 1;
            repl_state.last_result_is_void = 0;
            repl_store_ans_value(result);
        } else {
            repl_state.last_answer = 0;
            repl_state.last_answer_valid = 0;
            repl_state.last_result_is_void = 1;
            repl_store_ans_value(0);
        }
        repl_state.last_eval_ms = end_ms - start_ms;
        repl_state.new_answer = 1;
    }

    repl_commit_state();

    kfree(source);
    return 0;
}

static int cc_name_starts_with(const char *s, const char *prefix) {
    int i = 0;
    while (prefix[i]) {
        if (s[i] != prefix[i])
            return 0;
        i++;
    }
    return 1;
}

/* JIT Mode - Compile and Execute */

int cupidc_jit_status(const char *path) {
    serial_printf("[cupidc] JIT compile: %s\n", path);

    /* Read and preprocess source file */
    serial_printf("[cupidc] preprocess begin\n");
    char *source = cc_preprocess_source(path, 1);
    if (!source) {
        serial_printf("[cupidc] preprocess failed\n");
        return -1;
    }
    serial_printf("[cupidc] preprocess done\n");

    /* Heap-allocate compiler state (~24KB - too large for stack) */
    cc_state_t *cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return -1;
    }
    if (cc_init_state(cc, 1) < 0) {
        kfree(cc);
        kfree(source);
        return -1;
    }

    /* Lex + parse + generate code */
    serial_printf("[cupidc] parse begin\n");
    cc_lex_init(cc, source);
    cc_parse_program(cc);
    serial_printf("[cupidc] parse end\n");

    if (cc->error) {
        serial_printf("[cupidc] parse produced error: %s", cc->error_msg);
        print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    if (!cc->has_entry) {
        serial_printf("[cupidc] no entry after parse (has_entry=0)\n");
        print("CupidC: no entry point found (main or top-level statements)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    serial_printf("[cupidc] Compiled: %u bytes code, %u bytes data\n", cc->code_pos, cc->data_pos);

    /* Guard: reject programs that exceed JIT region limits */
    if (cc->code_pos > CC_MAX_CODE) {
        serial_printf("[cupidc] ERROR: code size %u exceeds max %u\n", cc->code_pos,
                      (unsigned)CC_MAX_CODE);
        print("CupidC: program too large (code overflow)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }
    if (cc->data_pos > CC_MAX_DATA) {
        serial_printf("[cupidc] ERROR: data size %u exceeds max %u\n", cc->data_pos,
                      (unsigned)CC_MAX_DATA);
        print("CupidC: program too large (data overflow)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    /* JIT code/data regions are permanently reserved at boot by pmm_init()
     * so the heap never allocates into them.  Just copy and execute.*/

    /* Save the current JIT regions BEFORE overwriting (for nested JIT programs).
     * This must happen before the memcpy so we preserve the previous program.*/
    if (!shell_jit_program_start(path)) {
        print("CupidC: cannot launch nested JIT program (snapshot failed)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return -1;
    }

    /* Copy code and data to execution regions */
    memcpy((void *)CC_JIT_CODE_BASE, cc->code, cc->code_pos);
    memcpy((void *)CC_JIT_DATA_BASE, cc->data, cc->data_pos);

    /* Execute compile-time #exe functions once before normal entry. */
    {
        uint32_t called_offsets[CC_PP_MAX_EXE_FUNCS];
        int called_count = 0;
        int i;
        for (i = 0; i < cc->sym_count; i++) {
            cc_symbol_t *sym = &cc->symbols[i];
            if (sym->kind != SYM_FUNC || !sym->is_defined)
                continue;
            if (!cc_name_starts_with(sym->name, "__cc_exe_"))
                continue;

            /* Dedup duplicate function symbols that share the same offset. */
            {
                int j;
                int seen = 0;
                for (j = 0; j < called_count; j++) {
                    if (called_offsets[j] == (uint32_t)sym->offset) {
                        seen = 1;
                        break;
                    }
                }
                if (seen)
                    continue;
            }

            {
                uint32_t fn_addr = CC_JIT_CODE_BASE + (uint32_t)sym->offset;
                void (*fn)(void);
                memcpy(&fn, &fn_addr, sizeof(fn));
                fn();
            }

            if (called_count < CC_PP_MAX_EXE_FUNCS) {
                called_offsets[called_count++] = (uint32_t)sym->offset;
            }
        }
    }

    /* Calculate entry point */
    uint32_t entry_addr = CC_JIT_CODE_BASE + cc->entry_offset;
    void (*entry_fn)(void);
    memcpy(&entry_fn, &entry_addr, sizeof(entry_fn));

    serial_printf("[cupidc] Executing at 0x%x\n", entry_addr);

    /* Check stack health before execution */
    stack_guard_check();

    /* Execute the program directly (JIT - synchronous) */
    entry_fn();

    /* Mark program as finished (routes GUI keyboard input back to shell) */
    shell_jit_program_end();

    /* Check stack health after execution */
    uint32_t usage_after = stack_usage_current();
    uint32_t usage_peak = stack_usage_peak();
    stack_guard_check();

    serial_printf("[cupidc] JIT execution complete (stack: %u bytes used, peak: "
                  "%u bytes)\n",
                  usage_after, usage_peak);

    /* Warn if stack usage is high */
    if (usage_peak > STACK_SIZE / 2) {
        serial_printf("[cupidc] WARNING: High stack usage detected (%u KB / %u KB)\n",
                      usage_peak / 1024, STACK_SIZE / 1024);
    }

    /* Clean up - do NOT release the JIT region; it stays reserved */
    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
    return 0;
}

void cupidc_jit(const char *path) {
    (void)cupidc_jit_status(path);
}

/* AOT Mode - Compile to ELF Binary */

void cupidc_aot(const char *src_path, const char *out_path) {
    serial_printf("[cupidc] AOT compile: %s -> %s\n", src_path, out_path);

    /* Read and preprocess source file */
    char *source = cc_preprocess_source(src_path, 0);
    if (!source)
        return;

    /* Heap-allocate compiler state (~24KB - too large for stack) */
    cc_state_t *cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return;
    }
    if (cc_init_state(cc, 0) < 0) {
        kfree(cc);
        kfree(source);
        return;
    }

    /* Lex + parse + generate code */
    cc_lex_init(cc, source);
    cc_parse_program(cc);

    if (cc->error) {
        print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    if (!cc->has_entry) {
        print("CupidC: no entry point found (main or top-level statements)\n");
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    print("Compiled: ");
    print_int(cc->code_pos);
    print(" bytes code, ");
    print_int(cc->data_pos);
    print(" bytes data\n");

    /* Write ELF binary */
    int r = cc_write_elf(cc, out_path);
    if (r < 0) {
        print("CupidC: failed to write output file\n");
    } else {
        print("Written to ");
        print(out_path);
        print("\n");
    }

    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
}

void cupidc_dis(const char *src_path, dis_output_fn out_fn) {
    char *source;
    cc_state_t *cc;
    dis_sym_t syms[DIS_MAX_SYMS];
    int i;
    int nsyms = 0;

    if (!src_path || src_path[0] == '\0') {
        if (out_fn)
            out_fn("cupidc dis: invalid source path\n");
        else
            print("cupidc dis: invalid source path\n");
        return;
    }

    source = cc_preprocess_source(src_path, 1);
    if (!source)
        return;

    cc = kmalloc(sizeof(cc_state_t));
    if (!cc) {
        if (out_fn)
            out_fn("CupidC: out of memory for compiler state\n");
        else
            print("CupidC: out of memory for compiler state\n");
        kfree(source);
        return;
    }

    if (cc_init_state(cc, 1) < 0) {
        kfree(cc);
        kfree(source);
        return;
    }

    cc_lex_init(cc, source);
    cc_parse_program(cc);

    if (cc->error) {
        if (out_fn)
            out_fn(cc->error_msg);
        else
            print(cc->error_msg);
        kfree(source);
        cc_cleanup_state(cc);
        kfree(cc);
        return;
    }

    for (i = 0; i < cc->sym_count && nsyms < DIS_MAX_SYMS; i++) {
        const cc_symbol_t *sym = &cc->symbols[i];
        int k;

        if (sym->kind != SYM_FUNC || !sym->is_defined) {
            continue;
        }

        syms[nsyms].addr = CC_JIT_CODE_BASE + (uint32_t)sym->offset;
        for (k = 0; k < (int)sizeof(syms[nsyms].name) - 1; k++) {
            char c = sym->name[k];
            syms[nsyms].name[k] = c;
            if (c == '\0') {
                break;
            }
        }
        syms[nsyms].name[sizeof(syms[nsyms].name) - 1] = '\0';
        nsyms++;
    }

    dis_disassemble(cc->code, cc->code_pos, CC_JIT_CODE_BASE, syms, nsyms, out_fn);

    kfree(source);
    cc_cleanup_state(cc);
    kfree(cc);
}
