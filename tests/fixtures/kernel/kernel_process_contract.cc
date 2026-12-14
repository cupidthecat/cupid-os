/**
 * @file kernel_process_contract.cc
 * @brief Test process startup, scheduling and image ownership on the host.
 *
 * Simulate two CPUs and record lock handoffs, reschedule requests and
 * stack releases. The compiler cases also check which process can use
 * its heap and when the kernel reclaims outstanding allocations.
 */

#include "process.h"
#include "memory.h"
#include "percpu.h"
#include "bkl.h"
#include "shell.h"
#include "gui.h"
#include "kernel.h"
#include "serial.h"
#include "string.h"
#include "smp.h"
#include "gfx2d.h"
#include "gfx2d_icons.h"
#include "timer.h"

#define TEST_STACK_COUNT (MAX_PROCESSES + 2u)
#define TEST_COMPILER_BLOCKS 2u

per_cpu_t kernel_contract_cpu;
per_cpu_t kernel_contract_remote_cpu;
per_cpu_t *kernel_contract_this_cpu = &kernel_contract_cpu;
int smp_cpu_count_var = 1;

static uint8_t test_stacks[TEST_STACK_COUNT][DEFAULT_STACK_SIZE]
    __attribute__((aligned(16)));
static uint8_t test_compiler_stack[COMPILER_EXEC_STACK_SIZE] __attribute__((aligned(16)));
static uint8_t test_compiler_blocks[TEST_COMPILER_BLOCKS][128u] __attribute__((aligned(16)));
static bool test_compiler_stack_used;
static bool test_compiler_block_used[TEST_COMPILER_BLOCKS];
static uint32_t test_compiler_frees;
static bool test_stack_used[TEST_STACK_COUNT];
static uint32_t test_stack_allocations;
static uint32_t test_stack_frees;
static uint32_t test_pmm_releases;
static uint32_t test_last_release_base;
static uint32_t test_last_release_size;
static uint32_t test_bkl_depth;
static uint32_t test_bkl_normal_unlocks;
static uint32_t test_bkl_handoff_releases;
static uint32_t test_bkl_unlock_underflows;
static uint32_t test_bkl_handoff_violations;
static uint32_t test_reschedule_calls;
static int test_last_reschedule_cpu = -1;
static uint32_t test_resume_esp;
static void *test_resume_eip;
static bool test_resume_armed;
static uint32_t test_resume_eflags;
static bool test_enter_new_process;
static uint32_t test_initial_stack_residue;
static uint32_t test_entry_calls;
static uint32_t test_entry_arg;
static uint32_t test_outer_eflags = 0x00000202u;

void context_switch(process_t *old_proc, process_t *new_proc,
                    uint32_t resume_eflags)
    __attribute__((noreturn));
void context_switch_resume(void);

static bool descriptor_is_empty(const process_image_t *image) {
    return image->base == 0u && image->size == 0u &&
           image->ownership == PROCESS_IMAGE_NONE &&
           image->lease_generation == 0u;
}

static bool strings_equal(const char *left, const char *right) {
    uint32_t i = 0u;
    while (left[i] != '\0' && right[i] != '\0') {
        if (left[i] != right[i]) {
            return false;
        }
        i++;
    }
    return left[i] == right[i];
}

static void dummy_entry(void) {
}

void *memset(void *destination, int value, size_t count) {
    uint8_t *bytes = (uint8_t *)destination;
    for (size_t i = 0u; i < count; i++) {
        bytes[i] = (uint8_t)value;
    }
    return destination;
}

void *memcpy(void *destination, const void *source, size_t count) {
    uint8_t *out = (uint8_t *)destination;
    const uint8_t *in = (const uint8_t *)source;
    for (size_t i = 0u; i < count; i++) {
        out[i] = in[i];
    }
    return destination;
}

void *kmalloc_debug(size_t size, const char *file, uint32_t line) {
    (void)file;
    (void)line;
    if (size == COMPILER_EXEC_STACK_SIZE && !test_compiler_stack_used) {
        test_compiler_stack_used = true;
        test_stack_allocations++;
        return test_compiler_stack;
    }
    if (size < sizeof(test_compiler_blocks[0])) {
        for (uint32_t i = 0u; i < TEST_COMPILER_BLOCKS; i++) {
            if (!test_compiler_block_used[i]) {
                test_compiler_block_used[i] = true;
                return test_compiler_blocks[i] + 1u;
            }
        }
        return NULL;
    }
    if (size > DEFAULT_STACK_SIZE) {
        return NULL;
    }
    for (uint32_t i = 0u; i < TEST_STACK_COUNT; i++) {
        if (!test_stack_used[i]) {
            test_stack_used[i] = true;
            test_stack_allocations++;
            return test_stacks[i];
        }
    }
    return NULL;
}

void kfree(void *pointer) {
    if (!pointer) {
        return;
    }
    if (pointer == test_compiler_stack && test_compiler_stack_used) {
        test_compiler_stack_used = false;
        test_stack_frees++;
        return;
    }
    for (uint32_t i = 0u; i < TEST_COMPILER_BLOCKS; i++) {
        if (pointer == test_compiler_blocks[i] + 1u && test_compiler_block_used[i]) {
            test_compiler_block_used[i] = false;
            test_compiler_frees++;
            return;
        }
    }
    for (uint32_t i = 0u; i < TEST_STACK_COUNT; i++) {
        if (pointer == test_stacks[i] && test_stack_used[i]) {
            test_stack_used[i] = false;
            test_stack_frees++;
            return;
        }
    }
}

void pmm_release_region(uint32_t start, uint32_t size) {
    test_pmm_releases++;
    test_last_release_base = start;
    test_last_release_size = size;
}

void bkl_lock(void) {
    if (this_cpu()->bkl_depth == 0u) {
        this_cpu()->bkl_eflags_saved = test_outer_eflags;
    }
    this_cpu()->bkl_depth++;
    test_bkl_depth++;
}

void bkl_unlock(void) {
    if (test_bkl_depth == 0u || this_cpu()->bkl_depth == 0u) {
        test_bkl_unlock_underflows++;
        return;
    }
    test_bkl_depth--;
    this_cpu()->bkl_depth--;
    if (this_cpu()->bkl_depth == 0u) {
        test_bkl_normal_unlocks++;
        process_reschedule_if_pending();
    }
}

bool bkl_held_by_this_cpu(void) {
    return test_bkl_depth != 0u;
}

bool bkl_is_initialized(void) {
    return true;
}

uint32_t bkl_context_switch_eflags(void) {
    return this_cpu()->bkl_eflags_saved;
}

bool bkl_context_switch_release(void) {
    if (test_bkl_depth != 1u || this_cpu()->bkl_depth != 1u) {
        test_bkl_handoff_violations++;
        return false;
    }
    test_bkl_depth = 0u;
    this_cpu()->bkl_depth = 0u;
    test_bkl_handoff_releases++;
    return true;
}

void context_switch(process_t *old_proc, process_t *new_proc,
                    uint32_t resume_eflags) {
    (void)old_proc;
    if (!test_resume_armed) {
        for (;;) {
        }
    }
    uint32_t resume_esp = test_resume_esp;
    void *resume_eip = test_resume_eip;
    test_resume_eflags = resume_eflags;
    if (!bkl_context_switch_release()) {
        for (;;) {
        }
    }
    if (test_enter_new_process) {
        test_enter_new_process = false;
        test_initial_stack_residue = new_proc->context.esp & 15u;
        if (test_initial_stack_residue == 12u) {
            __asm__ volatile("movl %0, %%esp; jmp *%1"
                             : : "r"(new_proc->context.esp), "r"(new_proc->context.eip)
                             : "memory");
            __builtin_unreachable();
        }
    }
    test_resume_armed = false;
    __asm__ volatile("movl %0, %%esp; jmp *%1"
                     : : "r"(resume_esp), "r"(resume_eip) : "memory");
    __builtin_unreachable();
}

void context_switch_resume(void) {
}

void kernel_check_reschedule(void) {
}

void kernel_clear_reschedule(void) {
}

static uint32_t test_jit_start;
static uint32_t test_jit_end;

bool shell_jit_uses_region(uint32_t start, uint32_t end) {
    return test_jit_start != 0u && start < test_jit_end && test_jit_start < end;
}

void shell_jit_discard_by_owner(uint32_t pid) {
    (void)pid;
}

int gui_destroy_windows_by_owner(uint32_t owner_pid) {
    (void)owner_pid;
    return 0;
}

uint32_t timer_get_uptime_ms(void) {
    return 0u;
}

void gui_release_process_paint(uint32_t owner_pid) {
    (void)owner_pid;
}

int gfx2d_try_release_process_ownership(uint32_t pid) {
    (void)pid;
    return 1;
}

int gfx2d_icons_try_release_process_callbacks(uint32_t pid) {
    (void)pid;
    return 1;
}

int shell_jit_suspended_count(void) {
    return 0;
}

const char *shell_jit_suspended_get_name(int index) {
    (void)index;
    return "";
}

void shell_jit_program_kill_at(int index) {
    (void)index;
}

void print(const char *text) {
    (void)text;
}

void print_int(uint32_t value) {
    (void)value;
}

void serial_printf(const char *format, ...) {
    (void)format;
}

void klog(log_level_t level, const char *format, ...) {
    (void)level;
    (void)format;
}

void smp_reschedule(int cpu_id) {
    test_reschedule_calls++;
    test_last_reschedule_cpu = cpu_id;
    if (cpu_id == 0) {
        percpu_request_reschedule(&kernel_contract_cpu);
    }
}

static void hosted_call_void(void (*operation)(void)) {
    __asm__ volatile(
        "pushl %%ebp\n\t"
        "pushl %%ebx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "movl %%esp, %0\n\t"
        "leal 1f, %%eax\n\t"
        "movl %%eax, %1\n\t"
        "movb $1, %2\n\t"
        "call *%3\n\t"
        "1:\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%ebx\n\t"
        "popl %%ebp\n\t"
        : "=m"(test_resume_esp), "=m"(test_resume_eip),
          "=m"(test_resume_armed)
        : "m"(operation)
        : "eax", "ecx", "edx", "memory", "cc");
}

static void hosted_schedule_once(void) {
    hosted_call_void(schedule);
}

static void hosted_kill(uint32_t pid) {
    void (*operation)(uint32_t) = process_kill;
    __asm__ volatile(
        "pushl %%ebp\n\t"
        "pushl %%ebx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "movl %%esp, %0\n\t"
        "leal 1f, %%eax\n\t"
        "movl %%eax, %1\n\t"
        "movb $1, %2\n\t"
        "pushl %4\n\t"
        "call *%3\n\t"
        "addl $4, %%esp\n\t"
        "1:\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%ebx\n\t"
        "popl %%ebp\n\t"
        : "=m"(test_resume_esp), "=m"(test_resume_eip),
          "=m"(test_resume_armed)
        : "m"(operation), "m"(pid)
        : "eax", "ecx", "edx", "memory", "cc");
}

static int run_claim_busy_discard(void) {
    process_image_t image = {0};
    process_image_t busy = {0};
    process_image_t next = {0};

    if (!process_external_image_claim(&image) ||
        image.base != EXTERNAL_EXEC_ARENA_START ||
        image.size != EXTERNAL_EXEC_ARENA_END - EXTERNAL_EXEC_ARENA_START ||
        image.ownership != PROCESS_IMAGE_EXTERNAL_LEASE ||
        image.lease_generation == 0u) {
        return 1;
    }
    uint32_t first_generation = image.lease_generation;
    if (process_external_image_claim(&busy) || !descriptor_is_empty(&busy)) {
        return 2;
    }
    process_image_discard(&image);
    if (!descriptor_is_empty(&image) || test_pmm_releases != 0u) {
        return 3;
    }
    if (!process_external_image_claim(&next) ||
        next.lease_generation == first_generation) {
        return 4;
    }
    process_image_discard(&next);
    return test_bkl_depth == 0u ? 0 : 5;
}

static int run_stale_discard(void) {
    process_image_t first = {0};
    process_image_t active = {0};
    process_image_t stale;
    process_image_t busy = {0};
    process_image_t final = {0};

    if (!process_external_image_claim(&first)) {
        return 1;
    }
    stale = first;
    process_image_discard(&first);
    if (!process_external_image_claim(&active) ||
        active.lease_generation == stale.lease_generation) {
        return 2;
    }
    process_image_discard(&stale);
    if (!descriptor_is_empty(&stale) || process_external_image_claim(&busy)) {
        return 3;
    }
    process_image_discard(&active);
    if (!process_external_image_claim(&final)) {
        return 4;
    }
    process_image_discard(&final);
    return 0;
}

static int create_idle_slot(void) {
    uint32_t pid = process_create(dummy_entry, "idle", DEFAULT_STACK_SIZE);
    return pid == 1u ? 0 : 1;
}

static int run_consume_and_kill(void) {
    process_image_t image = {0};
    process_image_t busy = {0};
    process_image_t next = {0};

    if (create_idle_slot() != 0 || !process_external_image_claim(&image)) {
        return 1;
    }
    uint32_t generation = image.lease_generation;
    uint32_t pid = process_create_with_arg_image_ex(
        dummy_entry, "external", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_EXTERNAL, &image);
    if (pid != 2u || !descriptor_is_empty(&image) ||
        process_get_count() != 2u || process_external_image_claim(&busy)) {
        return 2;
    }
    process_kill(pid);
    if (process_get_count() != 1u || test_stack_frees != 1u ||
        test_pmm_releases != 0u) {
        return 3;
    }
    if (!process_external_image_claim(&next) ||
        next.lease_generation == generation) {
        return 4;
    }
    process_image_discard(&next);
    return 0;
}

static int run_failed_consume(void) {
    process_image_t image = {0};
    process_image_t busy = {0};

    if (create_idle_slot() != 0 || !process_external_image_claim(&image)) {
        return 1;
    }
    process_image_t original = image;
    uint32_t pid = process_create_with_arg_image_ex(
        dummy_entry, "wrong-domain", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_KERNEL, &image);
    if (pid != 0u || image.base != original.base ||
        image.size != original.size || image.ownership != original.ownership ||
        image.lease_generation != original.lease_generation ||
        process_external_image_claim(&busy)) {
        return 2;
    }
    process_image_discard(&image);
    if (!descriptor_is_empty(&image)) {
        return 3;
    }
    return 0;
}

static uint32_t create_running_external(uint32_t *generation) {
    process_image_t image = {0};
    if (create_idle_slot() != 0 || !process_external_image_claim(&image)) {
        return 0u;
    }
    *generation = image.lease_generation;
    uint32_t pid = process_create_with_arg_image_ex(
        dummy_entry, "running", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_EXTERNAL, &image);
    if (pid != 2u || !descriptor_is_empty(&image)) {
        return 0u;
    }
    kernel_contract_cpu.cpu_id = 0u;
    kernel_contract_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    process_start_scheduler();
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != pid ||
        process_get_state(pid) != (int)PROCESS_RUNNING ||
        test_bkl_depth != 0u || test_resume_armed ||
        test_bkl_handoff_releases != 1u ||
        test_bkl_unlock_underflows != 0u ||
        test_resume_eflags != test_outer_eflags) {
        return 0u;
    }
    return pid;
}

static void returning_entry(void) {
    test_entry_calls++;
}

static void returning_entry_with_arg(uint32_t arg) {
    test_entry_arg = arg;
    returning_entry();
}

static int run_first_dispatch(bool with_arg) {
    if (create_idle_slot() != 0)
        return 1;
    uint32_t argument = 0x18f0ab1eu;
    uint32_t pid = with_arg
        ? process_create_with_arg((void (*)(void))returning_entry_with_arg,
                                  "returning", DEFAULT_STACK_SIZE, argument)
        : process_create(returning_entry, "returning", DEFAULT_STACK_SIZE);
    if (pid != 2u)
        return 2;

    process_start_scheduler();
    test_enter_new_process = true;
    hosted_schedule_once();
    if (test_enter_new_process || test_initial_stack_residue != 12u)
        return 3;
    if (test_entry_calls != 1u || test_entry_arg != (with_arg ? argument : 0u))
        return 4;
    if (kernel_contract_cpu.current_pid != 1u ||
        process_get_state(pid) != (int)PROCESS_TERMINATED ||
        test_bkl_handoff_releases != 2u || test_stack_frees != 0u)
        return 5;
    if (process_create(dummy_entry, "replacement", DEFAULT_STACK_SIZE) != pid ||
        test_stack_frees != 1u)
        return 6;
    return 0;
}

static int run_schedule_handoff(void) {
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u || test_bkl_handoff_violations != 0u ||
        test_bkl_normal_unlocks == 0u) {
        return 1;
    }

    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != 1u ||
        test_bkl_handoff_releases != 2u ||
        test_bkl_unlock_underflows != 0u) {
        return 2;
    }

    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != pid ||
        test_bkl_handoff_releases != 3u ||
        test_bkl_unlock_underflows != 0u) {
        return 3;
    }

    return test_bkl_handoff_violations == 0u ? 0 : 4;
}

static int run_no_switch_unlock(void) {
    if (create_idle_slot() != 0) return 1;
    kernel_contract_cpu.cpu_id = 0u;
    kernel_contract_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    process_start_scheduler();
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != 1u ||
        test_bkl_handoff_releases != 1u) {
        return 2;
    }

    uint32_t unlocks = test_bkl_normal_unlocks;
    schedule();
    if (kernel_contract_cpu.current_pid != 1u ||
        test_bkl_handoff_releases != 1u ||
        test_bkl_normal_unlocks != unlocks + 1u ||
        test_bkl_depth != 0u || test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    return 0;
}

static int run_remote_idle_owned(void) {
    if (create_idle_slot() != 0) return 1;
    kernel_contract_cpu.cpu_id = 0u;
    kernel_contract_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    process_start_scheduler();
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != 1u ||
        test_bkl_handoff_releases != 1u || test_resume_armed) {
        return 2;
    }

    kernel_contract_remote_cpu.cpu_id = 1u;
    kernel_contract_remote_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    uint32_t handoffs = test_bkl_handoff_releases;
    uint32_t unlocks = test_bkl_normal_unlocks;
    hosted_schedule_once();
    if (kernel_contract_remote_cpu.current_pid != 0u ||
        kernel_contract_cpu.current_pid != 1u ||
        process_get_state(1u) != (int)PROCESS_RUNNING ||
        test_bkl_handoff_releases != handoffs ||
        test_bkl_normal_unlocks != unlocks + 1u ||
        test_bkl_depth != 0u || this_cpu()->bkl_depth != 0u ||
        test_bkl_unlock_underflows != 0u || !test_resume_armed) {
        return 3;
    }
    test_resume_armed = false;
    return 0;
}

static int run_compiler_lease_cleanup(void) {
    process_image_t compiler = {0};
    process_image_t ordinary = {0};
    process_image_t busy = {0};
    if (create_idle_slot() != 0 || !process_external_image_claim(&ordinary) ||
        !process_compiler_image_claim(&compiler) || process_compiler_image_claim(&busy) ||
        !descriptor_is_empty(&busy)) return 1;

    void (*entry)(void) = (void (*)(void))COMPILER_EXEC_ARENA_START;
    uint32_t generation = compiler.lease_generation;
    if (process_create_with_arg_image_ex(entry, "short-stack", DEFAULT_STACK_SIZE,
                                          0u, PROCESS_DOMAIN_EXTERNAL, &compiler) != 0u ||
        process_create_with_arg_image_ex(dummy_entry, "wrong-entry", COMPILER_EXEC_STACK_SIZE,
                                          0u, PROCESS_DOMAIN_EXTERNAL, &compiler) != 0u ||
        compiler.lease_generation != generation) return 2;

    uint32_t pid = process_create_with_arg_image_ex(entry, "compiler", COMPILER_EXEC_STACK_SIZE,
                                                     0u, PROCESS_DOMAIN_EXTERNAL, &compiler);
    if (pid != 2u || !descriptor_is_empty(&compiler) ||
        process_compiler_allocate(32u) != NULL) return 3;

    process_start_scheduler();
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != pid || !test_compiler_stack_used) return 4;
    void *released = process_compiler_allocate(32u);
    void *outstanding = process_compiler_allocate(32u);
    if (!released || !outstanding || released == outstanding ||
        ((uint32_t)released & 15u) != 0u || ((uint32_t)outstanding & 15u) != 0u ||
        process_compiler_allocate(TOTAL_MEMORY_BYTES + 1u) != NULL) return 5;

    kernel_contract_remote_cpu.cpu_id = 1u;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    process_compiler_release(outstanding);
    if (test_compiler_frees != 0u || process_compiler_allocate(32u) != NULL) return 6;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    process_compiler_release(released);
    process_compiler_release(released);
    if (test_compiler_frees != 1u || process_compiler_allocate(0u) != NULL) return 7;

    hosted_kill(pid);
    if (test_compiler_frees != 1u || test_stack_frees != 0u ||
        process_compiler_allocate(32u) != NULL) return 8;
    if (!process_compiler_image_claim(&compiler) || compiler.lease_generation == generation ||
        test_compiler_frees != 2u || test_stack_frees != 1u || test_compiler_stack_used ||
        test_pmm_releases != 0u || process_external_image_claim(&busy)) return 9;
    process_image_discard(&compiler);
    process_image_discard(&ordinary);
    return 0;
}

static int run_terminated_ap_idle_context(void) {
    process_image_t image = {0};
    process_image_t next = {0};
    if (create_idle_slot() != 0) return 1;

    kernel_contract_cpu.cpu_id = 0u;
    kernel_contract_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    process_start_scheduler();
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != 1u || test_resume_armed) return 2;

    if (!process_external_image_claim(&image)) return 3;
    uint32_t generation = image.lease_generation;
    uint32_t pid = process_create_with_arg_image_ex(
        dummy_entry, "ap-task", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_EXTERNAL, &image);
    if (pid != 2u || !descriptor_is_empty(&image)) return 4;

    kernel_contract_remote_cpu.cpu_id = 1u;
    kernel_contract_remote_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    hosted_schedule_once();
    if (kernel_contract_remote_cpu.current_pid != pid ||
        process_get_state(pid) != (int)PROCESS_RUNNING || test_resume_armed) {
        return 5;
    }

    uint32_t handoffs = test_bkl_handoff_releases;
    hosted_kill(pid);
    if (kernel_contract_remote_cpu.current_pid != 0u ||
        kernel_contract_cpu.current_pid != 1u ||
        process_get_state(pid) != (int)PROCESS_TERMINATED ||
        test_bkl_handoff_releases != handoffs + 1u || test_resume_armed ||
        test_bkl_depth != 0u || test_bkl_unlock_underflows != 0u) {
        return 6;
    }

    if (!process_external_image_claim(&next) || test_stack_frees != 1u ||
        next.lease_generation == generation || process_get_count() != 1u) {
        return 7;
    }
    process_image_discard(&next);
    return 0;
}

static int run_interrupt_defers_pending(void) {
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u) return 1;

    kernel_contract_cpu.interrupt_depth = 1u;
    percpu_request_reschedule(&kernel_contract_cpu);
    hosted_call_void(process_reschedule_if_pending);
    if (!percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != pid || !test_resume_armed) {
        return 2;
    }
    test_resume_armed = false;

    kernel_contract_cpu.interrupt_depth = 0u;
    hosted_call_void(process_reschedule_if_pending);
    if (percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != 1u || test_resume_armed ||
        test_bkl_depth != 0u || test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    return 0;
}

static int run_interrupt_direct_schedule_defers(void) {
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u) return 1;

    kernel_contract_cpu.interrupt_depth = 1u;
    uint32_t handoffs = test_bkl_handoff_releases;
    uint32_t unlocks = test_bkl_normal_unlocks;
    hosted_schedule_once();
    if (!percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != pid ||
        test_bkl_handoff_releases != handoffs ||
        test_bkl_normal_unlocks != unlocks || !test_resume_armed) {
        return 2;
    }
    test_resume_armed = false;

    kernel_contract_cpu.interrupt_depth = 0u;
    hosted_call_void(process_reschedule_if_pending);
    if (percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != 1u || test_resume_armed ||
        test_bkl_depth != 0u || test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    return 0;
}

static int run_if_clear_handoff(void) {
    uint32_t generation = 0u;
    test_outer_eflags = 0x00000002u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u || test_resume_eflags != 0x00000002u ||
        test_bkl_handoff_releases != 1u ||
        test_bkl_unlock_underflows != 0u) {
        return 1;
    }
    return 0;
}

static int run_nested_schedule_defers(void) {
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u) return 1;

    bkl_lock();
    uint32_t handoffs = test_bkl_handoff_releases;
    schedule();
    if (kernel_contract_cpu.current_pid != pid ||
        test_bkl_handoff_releases != handoffs ||
        this_cpu()->bkl_depth != 1u || test_bkl_depth != 1u ||
        !percpu_reschedule_is_pending(&kernel_contract_cpu)) {
        return 2;
    }
    hosted_call_void(bkl_unlock);
    if (kernel_contract_cpu.current_pid != 1u ||
        percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        test_bkl_handoff_releases != handoffs + 1u ||
        test_bkl_depth != 0u || test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    return 0;
}

static int run_deferred_self_reap(void) {
    process_image_t next = {0};
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    if (pid == 0u) return 1;

    hosted_kill(pid);
    if (kernel_contract_cpu.current_pid != 1u || test_stack_frees != 0u ||
        process_get_state(pid) != (int)PROCESS_TERMINATED ||
        test_bkl_depth != 0u || test_resume_armed) {
        return 2;
    }
    if (!process_external_image_claim(&next) || test_stack_frees != 1u ||
        next.lease_generation == generation || process_get_count() != 1u) {
        return 3;
    }
    process_image_discard(&next);
    return 0;
}

static int run_deferred_remote_reap(void) {
    process_image_t busy = {0};
    process_image_t next = {0};
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    if (pid == 0u) return 1;

    kernel_contract_remote_cpu.cpu_id = 1u;
    kernel_contract_remote_cpu.current_pid = 0u;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    process_kill(pid);
    if (process_get_state(pid) != (int)PROCESS_TERMINATED ||
        test_stack_frees != 0u || test_reschedule_calls != 1u ||
        test_last_reschedule_cpu != 0 ||
        !percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        process_external_image_claim(&busy)) {
        return 2;
    }

    kernel_contract_this_cpu = &kernel_contract_cpu;
    hosted_call_void(process_reschedule_if_pending);
    if (kernel_contract_cpu.current_pid != 1u || test_stack_frees != 0u ||
        percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        test_bkl_depth != 0u || test_resume_armed ||
        test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    if (!process_external_image_claim(&next) || test_stack_frees != 1u ||
        next.lease_generation == generation || process_get_count() != 1u) {
        return 4;
    }
    process_image_discard(&next);
    return 0;
}

static int run_pending_on_outer_unlock(void) {
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    (void)generation;
    if (pid == 0u) return 1;

    bkl_lock();
    percpu_request_reschedule(&kernel_contract_cpu);
    process_reschedule_if_pending();
    if (!percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != pid || this_cpu()->bkl_depth != 1u) {
        return 2;
    }
    hosted_call_void(bkl_unlock);
    if (percpu_reschedule_is_pending(&kernel_contract_cpu) ||
        kernel_contract_cpu.current_pid != 1u || test_bkl_depth != 0u ||
        test_bkl_unlock_underflows != 0u) {
        return 3;
    }
    return 0;
}

static int run_stack_canary_reap(void) {
    process_image_t next = {0};
    uint32_t generation = 0u;
    uint32_t pid = create_running_external(&generation);
    if (pid == 0u || !test_stack_used[1]) return 1;

    *(uint32_t *)test_stacks[1] = 0u;
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != 1u ||
        process_get_state(pid) != (int)PROCESS_TERMINATED ||
        test_stack_frees != 0u || test_bkl_unlock_underflows != 0u) {
        return 2;
    }
    if (!process_external_image_claim(&next) || test_stack_frees != 1u ||
        next.lease_generation == generation || process_get_count() != 1u) {
        return 3;
    }
    process_image_discard(&next);
    return 0;
}

static bool descriptor_equal(const process_image_t *left,
                             const process_image_t *right) {
    return left->base == right->base && left->size == right->size &&
           left->ownership == right->ownership &&
           left->lease_generation == right->lease_generation;
}

static int run_private_claims(void) {
    process_image_t cupidc = {0}, cupidasm = {0}, next = {0};
    if (create_idle_slot() != 0) return 1;

    /* An active JIT reserves its space but leaves the adjacent arena usable. */
    test_jit_start = CUPIDC_EXEC_ARENA_START;
    test_jit_end = CUPIDC_EXEC_ARENA_END;
    if (process_image_claim(&cupidc, PROCESS_IMAGE_CUPIDC_LEASE) ||
        !descriptor_is_empty(&cupidc) ||
        !process_image_claim(&cupidasm, PROCESS_IMAGE_CUPIDASM_LEASE)) return 2;
    test_jit_start = 0u;
    if (!process_image_claim(&cupidc, PROCESS_IMAGE_CUPIDC_LEASE)) return 3;

    bkl_lock();
    bool busy = process_runtime_image_busy(CUPIDC_EXEC_ARENA_START, CUPIDC_EXEC_ARENA_END);
    bool external_busy = process_runtime_image_busy(EXTERNAL_EXEC_ARENA_START, EXTERNAL_EXEC_ARENA_END);
    bkl_unlock();
    if (!busy || external_busy) return 4;

    uint32_t generation = cupidc.lease_generation;
    uint32_t pid = process_create_with_arg_image_ex(
        (void (*)(void))CUPIDC_EXEC_ARENA_START, "CupidC", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_EXTERNAL, &cupidc);
    if (pid != 2u || !descriptor_is_empty(&cupidc) ||
        process_image_claim(&next, PROCESS_IMAGE_CUPIDC_LEASE)) return 5;
    process_kill(pid);
    if (process_get_count() != 1u || test_stack_frees != 1u ||
        !process_image_claim(&next, PROCESS_IMAGE_CUPIDC_LEASE) ||
        next.lease_generation == generation) return 6;
    process_image_discard(&next);

    pid = process_create_with_arg_image_ex(
        (void (*)(void))CUPIDASM_EXEC_ARENA_START, "CupidASM", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_EXTERNAL, &cupidasm);
    if (pid != 2u || !descriptor_is_empty(&cupidasm)) return 7;
    process_kill(pid);
    if (process_get_count() != 1u || test_stack_frees != 2u ||
        test_pmm_releases != 0u) return 8;
    return 0;
}

static int run_private_wrong_domain(void) {
    process_image_t image = {0};
    if (create_idle_slot() != 0 ||
        !process_image_claim(&image, PROCESS_IMAGE_CUPIDC_LEASE)) return 1;
    process_image_t original = image;
    uint32_t pid = process_create_with_arg_image_ex(
        (void (*)(void))CUPIDC_EXEC_ARENA_START, "wrong-domain", DEFAULT_STACK_SIZE, 0u,
        PROCESS_DOMAIN_KERNEL, &image);
    if (pid != 0u || !descriptor_equal(&image, &original) ||
        test_stack_allocations != 1u || process_get_count() != 1u) return 2;
    process_image_discard(&image);
    return descriptor_is_empty(&image) ? 0 : 3;
}

static int run_invalid_private_ranges(void) {
    process_image_t claim = {0};
    if (create_idle_slot() != 0 ||
        !process_image_claim(&claim, PROCESS_IMAGE_CUPIDC_LEASE)) return 1;
    uint32_t size = claim.size;
    uint32_t generation = claim.lease_generation;
    process_image_t invalid[] = {
        {EXTERNAL_EXEC_ARENA_START, size, PROCESS_IMAGE_CUPIDC_LEASE, generation},
        {STACK_BOTTOM, size, PROCESS_IMAGE_CUPIDC_LEASE, generation},
        {CUPIDC_EXEC_ARENA_START + 1u, size, PROCESS_IMAGE_CUPIDC_LEASE, generation},
        {CUPIDC_EXEC_ARENA_START, size - 1u, PROCESS_IMAGE_CUPIDC_LEASE, generation},
        {CUPIDC_EXEC_ARENA_START, size + PAGE_SIZE, PROCESS_IMAGE_CUPIDC_LEASE, generation},
        {CUPIDC_EXEC_ARENA_START, size, PROCESS_IMAGE_CUPIDC_LEASE, generation + 1u},
        claim
    };
    const uint32_t count = (uint32_t)(sizeof(invalid) / sizeof(invalid[0]));
    for (uint32_t i = 0u; i < count; i++) {
        process_image_t original = invalid[i];
        uint32_t entry = i == count - 1u ? CUPIDC_EXEC_ARENA_END : CUPIDC_EXEC_ARENA_START;
        uint32_t pid = process_create_with_arg_image_ex(
            (void (*)(void))entry, "invalid-image", DEFAULT_STACK_SIZE, 0u,
            PROCESS_DOMAIN_EXTERNAL, &invalid[i]);
        if (pid != 0u || !descriptor_equal(&invalid[i], &original) ||
            test_stack_allocations != 1u || process_get_count() != 1u) return (int)(i + 2u);
    }
    process_image_discard(&claim);
    return 0;
}

static int run_descriptor_cleanup(void) {
    process_image_t image = {0};
    if (!process_image_claim(&image, PROCESS_IMAGE_CUPIDC_LEASE)) return 1;
    process_image_discard(&image);
    process_image_discard(&image);
    if (test_pmm_releases != 0u || test_last_release_base != 0u ||
        test_last_release_size != 0u || !descriptor_is_empty(&image)) return 2;
    return 0;
}

static int run_park_remote_owner(void) {
    if (create_idle_slot() != 0) return 1;
    process_start_scheduler();
    hosted_schedule_once();
    uint32_t pid = process_create(dummy_entry, "jit-owner", DEFAULT_STACK_SIZE);
    if (pid != 2u) return 2;
    if (process_park_jit_owner(pid) != PROCESS_PARK_REJECTED) return 3;

    kernel_contract_remote_cpu.cpu_id = 1u;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    hosted_schedule_once();
    if (kernel_contract_remote_cpu.current_pid != pid) return 4;

    kernel_contract_this_cpu = &kernel_contract_cpu;
    bkl_lock();
    process_park_result_t result = process_park_jit_owner(pid);
    process_park_result_t idle = process_park_jit_owner(1u);
    bkl_unlock();
    if (result != PROCESS_PARK_PENDING || idle != PROCESS_PARK_REJECTED ||
        test_reschedule_calls != 1u || test_last_reschedule_cpu != 1 ||
        process_get_state(pid) != (int)PROCESS_BLOCKED) return 5;
    process_unblock(pid);
    if (process_get_state(pid) != (int)PROCESS_RUNNING) return 6;

    bkl_lock();
    result = process_park_jit_owner(pid);
    bkl_unlock();
    if (result != PROCESS_PARK_PENDING) return 7;
    kernel_contract_this_cpu = &kernel_contract_remote_cpu;
    hosted_schedule_once();
    if (kernel_contract_remote_cpu.current_pid != 0u) return 8;
    kernel_contract_this_cpu = &kernel_contract_cpu;
    bkl_lock();
    result = process_park_jit_owner(pid);
    bkl_unlock();
    if (result != PROCESS_PARK_DETACHED) return 9;
    process_unblock(pid);
    if (process_get_state(pid) != (int)PROCESS_READY) return 10;
    hosted_schedule_once();
    if (kernel_contract_cpu.current_pid != pid) return 11;
    return 0;
}

static int __attribute__((used)) contract_main(int argc, char **argv) {
    if (argc != 2) {
        return 64;
    }
    if (strings_equal(argv[1], "compiler-lease-cleanup")) {
        return run_compiler_lease_cleanup();
    }
    if (strings_equal(argv[1], "claim-busy-discard")) {
        return run_claim_busy_discard();
    }
    if (strings_equal(argv[1], "stale-discard")) {
        return run_stale_discard();
    }
    if (strings_equal(argv[1], "consume-kill")) {
        return run_consume_and_kill();
    }
    if (strings_equal(argv[1], "failed-consume")) {
        return run_failed_consume();
    }
    if (strings_equal(argv[1], "deferred-self-reap")) {
        return run_deferred_self_reap();
    }
    if (strings_equal(argv[1], "deferred-remote-reap")) {
        return run_deferred_remote_reap();
    }
    if (strings_equal(argv[1], "first-dispatch")) {
        return run_first_dispatch(false);
    }
    if (strings_equal(argv[1], "first-dispatch-arg")) {
        return run_first_dispatch(true);
    }
    if (strings_equal(argv[1], "schedule-handoff")) {
        return run_schedule_handoff();
    }
    if (strings_equal(argv[1], "no-switch-unlock")) {
        return run_no_switch_unlock();
    }
    if (strings_equal(argv[1], "remote-idle-owned")) {
        return run_remote_idle_owned();
    }
    if (strings_equal(argv[1], "terminated-ap-idle-context")) {
        return run_terminated_ap_idle_context();
    }
    if (strings_equal(argv[1], "interrupt-defers-pending")) {
        return run_interrupt_defers_pending();
    }
    if (strings_equal(argv[1], "interrupt-direct-schedule-defers")) {
        return run_interrupt_direct_schedule_defers();
    }
    if (strings_equal(argv[1], "if-clear-handoff")) {
        return run_if_clear_handoff();
    }
    if (strings_equal(argv[1], "nested-schedule-defers")) {
        return run_nested_schedule_defers();
    }
    if (strings_equal(argv[1], "pending-on-outer-unlock")) {
        return run_pending_on_outer_unlock();
    }
    if (strings_equal(argv[1], "stack-canary-reap")) {
        return run_stack_canary_reap();
    }
    if (strings_equal(argv[1], "park-remote-owner")) {
        return run_park_remote_owner();
    }
    if (strings_equal(argv[1], "private-claims")) {
        return run_private_claims();
    }
    if (strings_equal(argv[1], "private-wrong-domain")) {
        return run_private_wrong_domain();
    }
    if (strings_equal(argv[1], "invalid-private-ranges")) {
        return run_invalid_private_ranges();
    }
    if (strings_equal(argv[1], "descriptor-cleanup")) {
        return run_descriptor_cleanup();
    }
    return 65;
}

#if defined(_WIN32)
int main(int argc, char **argv);

int main(int argc, char **argv) {
    return contract_main(argc, argv);
}
#else
void _start(void) __attribute__((naked, noreturn));

void _start(void) {
    __asm__("movl (%esp), %eax\n\t"
            "leal 4(%esp), %edx\n\t"
            "pushl %edx\n\t"
            "pushl %eax\n\t"
            "call contract_main\n\t"
            "movl %eax, %ebx\n\t"
            "movl $1, %eax\n\t"
            "int $0x80\n\t");
}
#endif
