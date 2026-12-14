/**
 * @file process.cc
 * @brief Manage process lifetimes and schedule ready tasks in round-robin order.
 *
 * All tasks run in ring 0 and share one address space. The process table
 * tracks stacks, image leases and CPU ownership. The reaper waits until
 * a terminated task has left its CPU before freeing its resources.
 *
 * schedule_locked selects a ready task under the big kernel lock. The
 * assembly routine in src/kernel/scheduler/context_switch.asm saves the
 * old stack pointer, callee-saved registers, flags and x87/SSE state.
 * It releases the lock after switching to the target stack and FPU state.
 *
 * A new process enters a cdecl trampoline that calls its entry function
 * and exits when it returns. A resumed process returns to its suspended
 * caller through context_switch_resume.
 * Secondary CPUs keep their own idle stacks so they can detach a task
 * without borrowing the boot processor's idle process.
 */

#include "process.h"
#include "bkl.h"
#include "debug.h"
#include "gfx2d.h"
#include "gfx2d_icons.h"
#include "gui.h"
#include "kernel.h"
#include "memory.h"
#include "percpu.h"
#include "serial.h"
#include "shell.h"
#include "simd.h"
#include "smp.h"
#include "string.h"
#include "timer.h"
#include "types.h"

extern void context_switch(process_t *old_proc, process_t *new_proc, uint32_t resume_eflags);
extern void context_switch_resume(void); /* resume label address */

_Static_assert(__alignof__(((process_t *)0)->fp_state) >= 16,
               "fp_state must be 16-byte aligned for FXSAVE/FXRSTOR");
_Static_assert(sizeof(((process_t *)0)->fp_state) == 512, "fp_state must be 512 bytes");

/* PCB field offsets baked into src/kernel/scheduler/context_switch.asm.  If any of
 * these asserts fire, update the matching %define in that file.*/
_Static_assert(__builtin_offsetof(process_t, context) + __builtin_offsetof(cpu_context_t, esp) ==
                   32,
               "PCB ESP offset baked into context_switch.asm "
               "(PCB_ESP_OFFSET=32)");
_Static_assert(__builtin_offsetof(process_t, context) + __builtin_offsetof(cpu_context_t, eip) ==
                   40,
               "PCB EIP offset baked into context_switch.asm "
               "(PCB_EIP_OFFSET=40)");
_Static_assert(__builtin_offsetof(process_t, context) + __builtin_offsetof(cpu_context_t, eflags) ==
                   44,
               "PCB EFLAGS offset baked into context_switch.asm "
               "(PCB_EFLAGS_OFFSET=44)");
_Static_assert(__builtin_offsetof(process_t, fp_state) == 80,
               "PCB fp_state offset baked into context_switch.asm "
               "(PCB_FP_STATE_OFFSET=80)");

static process_t process_table[MAX_PROCESSES];
/* Each CPU that enters the scheduler without a process (the AP idle loop)
 * captures that stack/FPU context here.  It is a scheduler refuge, not a PID:
 * a terminating AP task can switch back to its own idle stack without
 * stealing PID 1's single PCB/stack from another CPU. */
static process_t cpu_idle_contexts[SMP_MAX_CPUS] __attribute__((aligned(16)));
static bool cpu_idle_context_valid[SMP_MAX_CPUS];
static uint32_t next_schedule_index = 0;
static uint32_t process_count = 0;
static bool scheduler_active = false;
typedef struct {
    uint32_t base;
    uint32_t end;
    const char *name;
    uint32_t generation;
    uint32_t owner_pid;
    uint32_t next_generation;
} process_image_lease_t;

static process_image_lease_t image_leases[] = {
    [PROCESS_IMAGE_CUPIDC_LEASE] = {
        .base = CUPIDC_EXEC_ARENA_START, .end = CUPIDC_EXEC_ARENA_END, .name = "CupidC"},
    [PROCESS_IMAGE_EXTERNAL_LEASE] = {
        .base = EXTERNAL_EXEC_ARENA_START, .end = EXTERNAL_EXEC_ARENA_END, .name = "external"},
    [PROCESS_IMAGE_COMPILER_LEASE] = {
        .base = COMPILER_EXEC_ARENA_START, .end = COMPILER_EXEC_ARENA_END, .name = "compiler"},
    [PROCESS_IMAGE_CUPIDASM_LEASE] = {
        .base = CUPIDASM_EXEC_ARENA_START, .end = CUPIDASM_EXEC_ARENA_END, .name = "CupidASM"}
};

typedef struct compiler_allocation {
    struct compiler_allocation *next;
    void *payload;
} compiler_allocation_t;

#define COMPILER_HEAP_ALIGNMENT 16u
static compiler_allocation_t *compiler_allocations;
static uint32_t next_process_lifetime_generation = 0;

static const char *state_names[] = {"READY", "RUNNING", "BLOCKED", "TERMINATED"};

static const char *domain_names[] = {"kernel", "hosted", "external"};

static void idle_process(void);
static void process_delayed_kill_entry(uint32_t request_address);
static uint32_t find_free_slot(void);
static void process_reap_terminated_impl(void);
static void process_reap_terminated(void);
static void process_release_image_locked(process_t *process);
static bool process_cleanup_resources_locked(process_t *process);
static bool process_reclaim_locked(process_t *process);
static uint32_t process_create_common_locked(void (*entry_point)(void), const char *name,
                                             uint32_t stack_size, bool with_arg, uint32_t arg,
                                             process_domain_t domain, process_image_t *image);
static uint32_t process_create_common(void (*entry_point)(void), const char *name,
                                      uint32_t stack_size, bool with_arg, uint32_t arg,
                                      process_domain_t domain, process_image_t *image);

static void process_entry_trampoline(void (*entry_point)(void), uint32_t arg,
                                     uint32_t with_arg) {
    if (with_arg) {
        ((void (*)(uint32_t))entry_point)(arg);
    } else {
        entry_point();
    }
    process_exit();
    while (1) {
        __asm__ volatile("hlt");
    }
}

/*  *  Idle process - PID 1, always present
 **/
static void idle_process(void) {
    while (1) {
        /* Check if a reschedule was requested by the timer IRQ.
         * Without this, once the scheduler picks idle, no other
         * process would ever get CPU time back (since preemptive
         * scheduling is deferred, not done inside the IRQ).*/
        extern void kernel_check_reschedule(void);
        kernel_check_reschedule();
        __asm__ volatile("sti; hlt");
    }
}

typedef struct {
    uint32_t target_pid;
    uint32_t target_generation;
    uint32_t delay_ms;
    uint32_t wait_for_reuse;
} process_delayed_kill_request_t;

static void process_kill_expected(uint32_t pid, uint32_t expected_generation);

static bool process_pid_generation_changed(uint32_t pid, uint32_t expected_generation) {
    bool changed;
    if (pid == 0u || pid > MAX_PROCESSES)
        return false;
    bkl_lock();
    changed = process_table[pid - 1u].pid == pid &&
              process_table[pid - 1u].lifetime_generation != expected_generation;
    bkl_unlock();
    return changed;
}

static void process_delayed_kill_entry(uint32_t request_address) {
    process_delayed_kill_request_t *request = (process_delayed_kill_request_t *)request_address;
    uint32_t target_pid;
    uint32_t target_generation;
    uint32_t delay_ms;
    uint32_t wait_for_reuse;
    uint32_t start_ms;
    if (!request)
        return;
    target_pid = request->target_pid;
    target_generation = request->target_generation;
    delay_ms = request->delay_ms;
    wait_for_reuse = request->wait_for_reuse;
    kfree(request);

    if (wait_for_reuse) {
        while (!process_pid_generation_changed(target_pid, target_generation))
            process_yield();
        process_kill_expected(target_pid, target_generation);
        return;
    }

    start_ms = timer_get_uptime_ms();
    while ((uint32_t)(timer_get_uptime_ms() - start_ms) < delay_ms)
        process_yield();
    process_kill_expected(target_pid, target_generation);
}

/*  *  find_free_slot
 **/
static uint32_t find_free_slot(void) {
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].pid == 0) {
            return i;
        }
    }
    return MAX_PROCESSES;
}

static process_image_lease_t *process_image_lease(process_image_ownership_t ownership) {
    if ((uint32_t)ownership == 0u || (uint32_t)ownership >= sizeof(image_leases) / sizeof(image_leases[0]))
        return NULL;
    return &image_leases[ownership];
}

static bool compiler_worker_is_current(void) {
    uint32_t pid = this_cpu()->current_pid;
    if (pid == 0 || pid != image_leases[PROCESS_IMAGE_COMPILER_LEASE].owner_pid)
        return false;
    const process_t *owner = &process_table[pid - 1u];
    return owner->state == PROCESS_RUNNING && owner->on_cpu == this_cpu()->cpu_id;
}

void *process_compiler_allocate(size_t size) {
    if (size == 0 || size > TOTAL_MEMORY_BYTES)
        return NULL;
    compiler_allocation_t *allocation = NULL;
    bkl_lock();
    if (compiler_worker_is_current()) {
        allocation = kmalloc(sizeof(*allocation) + COMPILER_HEAP_ALIGNMENT - 1u + size);
        if (allocation) {
            uint32_t payload = (uint32_t)(allocation + 1);
            allocation->payload = (void *)((payload + COMPILER_HEAP_ALIGNMENT - 1u) &
                                            ~(COMPILER_HEAP_ALIGNMENT - 1u));
            allocation->next = compiler_allocations;
            compiler_allocations = allocation;
        }
    }
    bkl_unlock();
    return allocation ? allocation->payload : NULL;
}

void process_compiler_release(void *pointer) {
    if (!pointer)
        return;
    bkl_lock();
    if (compiler_worker_is_current()) {
        compiler_allocation_t **link = &compiler_allocations;
        while (*link && (*link)->payload != pointer)
            link = &(*link)->next;
        if (*link) {
            compiler_allocation_t *allocation = *link;
            *link = allocation->next;
            kfree(allocation);
        }
    }
    bkl_unlock();
}

static void process_release_image_locked(process_t *process) {
    if (!bkl_held_by_this_cpu()) {
        KERROR("process_release_image_locked requires BKL");
        return;
    }
    uint32_t generation = process->image_lease_generation;
    process_image_ownership_t ownership = process->image_ownership;

    /* Clear ownership before performing cleanup so every path is idempotent. */
    process->image_base = 0;
    process->image_size = 0;
    process->image_ownership = PROCESS_IMAGE_NONE;
    process->image_lease_generation = 0;

    process_image_lease_t *lease = process_image_lease(ownership);
    if (!lease)
        return;
    if (generation == 0 || generation != lease->generation || process->pid != lease->owner_pid) {
        serial_printf("[PROCESS] PID %u has stale %s image lease %u\n", process->pid,
                      lease->name, generation);
        return;
    }
    if (lease == &image_leases[PROCESS_IMAGE_COMPILER_LEASE]) {
        while (compiler_allocations) {
            compiler_allocation_t *allocation = compiler_allocations;
            compiler_allocations = allocation->next;
            kfree(allocation);
        }
    }
    serial_printf("[PROCESS] PID %u released %s image lease %u\n", process->pid,
                  lease->name, generation);
    lease->generation = 0;
    lease->owner_pid = 0;
}

static bool process_cleanup_resources_locked(process_t *process) {
    if (!process || !bkl_held_by_this_cpu() || process->pid == 0 ||
        process->state != PROCESS_TERMINATED || process->on_cpu != 0xFFu) {
        serial_printf("[PROCESS] Refused unsafe cleanup pid=%u state=%u "
                      "on_cpu=%u\n",
                      process ? process->pid : 0u, process ? (uint32_t)process->state : 0u,
                      process ? (uint32_t)process->on_cpu : 0u);
        return false;
    }

    uint32_t dead_pid = process->pid;
    int gui_cleanup_result;
    gui_release_process_paint(dead_pid);
    if (!gfx2d_try_release_process_ownership(dead_pid))
        return false;
    /* The image remains intact until callbacks have drained behind the
     * writer gate and their persistent icon slots are cleared. */
    if (!gfx2d_icons_try_release_process_callbacks(dead_pid))
        return false;
    shell_jit_discard_by_owner(dead_pid);
    gui_cleanup_result = gui_destroy_windows_by_owner(dead_pid);
    if (gui_cleanup_result == GUI_ERR_BUSY)
        return false;

    if (process->stack_base) {
        kfree(process->stack_base);
        process->stack_base = NULL;
    }
    process_release_image_locked(process);
    return true;
}

static bool process_reclaim_locked(process_t *process) {
    if (!process_cleanup_resources_locked(process)) {
        return false;
    }
    memset(process, 0, sizeof(process_t));
    if (process_count > 0) {
        process_count--;
    }
    return true;
}

static void process_reap_terminated_impl(void) {
    if (!bkl_held_by_this_cpu()) {
        KERROR("process_reap_terminated_impl requires BKL");
        return;
    }
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].state != PROCESS_TERMINATED || process_table[i].pid == 0 ||
            process_table[i].on_cpu != 0xFFu) {
            continue;
        }

        (void)process_reclaim_locked(&process_table[i]);
    }
}

static void process_reap_terminated(void) {
    bkl_lock();
    process_reap_terminated_impl();
    bkl_unlock();
}

/*  *  process_init
 **/
void process_init(void) {
    memset(process_table, 0, sizeof(process_table));
    memset(cpu_idle_contexts, 0, sizeof(cpu_idle_contexts));
    memset(cpu_idle_context_valid, 0, sizeof(cpu_idle_context_valid));
    this_cpu()->current_pid = 0;
    next_schedule_index = 0;
    process_count = 0;
    scheduler_active = false;
    for (uint32_t i = 1u; i < sizeof(image_leases) / sizeof(image_leases[0]); i++) {
        image_leases[i].generation = 0;
        image_leases[i].owner_pid = 0;
        image_leases[i].next_generation = 0;
    }
    compiler_allocations = NULL;
    next_process_lifetime_generation = 0;

    uint32_t pid = process_create(idle_process, "idle", DEFAULT_STACK_SIZE);
    if (pid != 1) {
        serial_printf("[PROCESS] FATAL: idle got PID %u\n", pid);
    }

    KINFO("Process subsystem initialized (idle PID 1)");
}

/*  *  process_create
 **/
static uint32_t process_create_common_locked(void (*entry_point)(void), const char *name,
                                             uint32_t stack_size, bool with_arg, uint32_t arg,
                                             process_domain_t domain, process_image_t *image) {
    process_reap_terminated_impl();

    if (!entry_point) {
        KERROR("process_create: NULL entry point");
        return 0;
    }
    process_image_lease_t *lease = image ? process_image_lease(image->ownership) : NULL;
    if (image) {
        bool range_valid = image->size > 0 && image->base <= 0xFFFFFFFFu - image->size;
        if (image->ownership == PROCESS_IMAGE_NONE) {
            range_valid = image->base == 0 && image->size == 0 && image->lease_generation == 0;
        } else if (lease) {
            range_valid = range_valid && image->base == lease->base &&
                          image->size == lease->end - lease->base &&
                          image->lease_generation != 0 &&
                          image->lease_generation == lease->generation &&
                          lease->owner_pid == 0 && domain == PROCESS_DOMAIN_EXTERNAL;
            if (image->ownership != PROCESS_IMAGE_EXTERNAL_LEASE)
                range_valid = range_valid && (uint32_t)entry_point >= lease->base &&
                              (uint32_t)entry_point < lease->end;
            if (image->ownership == PROCESS_IMAGE_COMPILER_LEASE)
                range_valid = range_valid && stack_size == COMPILER_EXEC_STACK_SIZE;
        } else {
            range_valid = false;
        }
        if (!range_valid) {
            KERROR("process_create: invalid image ownership metadata");
            return 0;
        }
    }
    if (process_count >= MAX_PROCESSES) {
        KWARN("process_create: table full (%u/%u)", process_count, (uint32_t)MAX_PROCESSES);
        return 0;
    }
    if (stack_size < 1024) {
        stack_size = DEFAULT_STACK_SIZE;
    }

    uint32_t slot = find_free_slot();
    if (slot >= MAX_PROCESSES) {
        KWARN("process_create: no free slot");
        return 0;
    }

    void *stack = kmalloc(stack_size);
    if (!stack) {
        KERROR("process_create: stack alloc failed (%u bytes)", stack_size);
        return 0;
    }

    /* Place canary at the bottom of the stack */
    *(uint32_t *)stack = STACK_CANARY;

    process_t *p = &process_table[slot];
    memset(p, 0, sizeof(process_t));

    p->on_cpu = 0xFFu; /* not running on any CPU yet */
    p->last_cpu = 0u;
    p->state = PROCESS_TERMINATED; /* not published until complete */
    p->stack_base = stack;
    p->stack_size = stack_size;
    if (domain > PROCESS_DOMAIN_EXTERNAL) {
        domain = PROCESS_DOMAIN_KERNEL;
    }
    p->domain = domain;
    next_process_lifetime_generation++;
    if (next_process_lifetime_generation == 0u)
        next_process_lifetime_generation++;
    p->lifetime_generation = next_process_lifetime_generation;

    /* Copy name */
    if (name) {
        uint32_t i = 0;
        while (name[i] && i < PROCESS_NAME_LEN - 1) {
            p->name[i] = name[i];
            i++;
        }
        p->name[i] = '\0';
    }

    /* Enter the trampoline with the cdecl entry alignment and three
     * arguments. The trampoline calls the application and handles return. */
    uint32_t top = ((uint32_t)stack + stack_size) & ~0xFu;
    uint32_t *sp = (uint32_t *)top - 5;
    sp[0] = 0u; /* The trampoline exits without returning. */
    sp[1] = (uint32_t)entry_point;
    sp[2] = arg;
    sp[3] = with_arg ? 1u : 0u;
    sp[4] = 0u; /* Padding above the arguments. */

    p->context.esp = (uint32_t)sp;
    p->context.eip = (uint32_t)process_entry_trampoline;
    p->context.eflags = 0x00000202u; /* reserved bit + interrupts enabled */

    /* Seed fp_state with a fresh FXSAVE from the currently-init'd FPU
     * so the first FXRSTOR into this process loads a valid image.  The
     * PCB was just memset to zero above; a zeroed 512-byte region is
     * technically an acceptable FXRSTOR source (MXCSR reserved bits =
     * 0), but grabbing a real snapshot is free and cleaner.*/
    __asm__ volatile("fxsave (%0)" : : "r"(p->fp_state) : "memory");

    if (image && image->ownership != PROCESS_IMAGE_NONE) {
        p->image_base = image->base;
        p->image_size = image->size;
        p->image_ownership = image->ownership;
        p->image_lease_generation = image->lease_generation;
        if (lease)
            lease->owner_pid = slot + 1u;
        image->base = 0;
        image->size = 0;
        image->ownership = PROCESS_IMAGE_NONE;
        image->lease_generation = 0;
    }

    /* PID is the publication field: scheduler readers ignore pid == 0. */
    p->state = PROCESS_READY;
    p->pid = slot + 1;

    process_count++;

    if (with_arg) {
        serial_printf("[PROCESS] Created PID %u \"%s\" domain=%s arg=0x%x "
                      "(stack=%u, entry=0x%x)\n",
                      p->pid, p->name, process_domain_name(p->domain), arg, stack_size,
                      (uint32_t)entry_point);
    } else {
        serial_printf("[PROCESS] Created PID %u \"%s\" domain=%s "
                      "(stack=%u, entry=0x%x)\n",
                      p->pid, p->name, process_domain_name(p->domain), stack_size,
                      (uint32_t)entry_point);
    }

    return p->pid;
}

static uint32_t process_create_common(void (*entry_point)(void), const char *name,
                                      uint32_t stack_size, bool with_arg, uint32_t arg,
                                      process_domain_t domain, process_image_t *image) {
    bkl_lock();
    uint32_t pid =
        process_create_common_locked(entry_point, name, stack_size, with_arg, arg, domain, image);
    bkl_unlock();
    return pid;
}

uint32_t process_create(void (*entry_point)(void), const char *name, uint32_t stack_size) {
    return process_create_common(entry_point, name, stack_size, false, 0, PROCESS_DOMAIN_KERNEL,
                                 NULL);
}

uint32_t process_create_ex(void (*entry_point)(void), const char *name, uint32_t stack_size,
                           process_domain_t domain) {
    return process_create_common(entry_point, name, stack_size, false, 0, domain, NULL);
}

/*  *  process_create_with_arg - like process_create but pushes one
 *  uint32_t argument onto the stack so the entry function receives it.
 **/
uint32_t process_create_with_arg(void (*entry_point)(void), const char *name, uint32_t stack_size,
                                 uint32_t arg) {
    return process_create_common(entry_point, name, stack_size, true, arg, PROCESS_DOMAIN_KERNEL,
                                 NULL);
}

uint32_t process_create_with_arg_ex(void (*entry_point)(void), const char *name,
                                    uint32_t stack_size, uint32_t arg, process_domain_t domain) {
    return process_create_common(entry_point, name, stack_size, true, arg, domain, NULL);
}

uint32_t process_create_with_arg_image_ex(void (*entry_point)(void), const char *name,
                                          uint32_t stack_size, uint32_t arg,
                                          process_domain_t domain, process_image_t *image) {
    return process_create_common(entry_point, name, stack_size, true, arg, domain, image);
}

bool process_runtime_image_busy(uint32_t start, uint32_t end) {
    /* A claim covers the copy and process creation, as well as the running image. */
    for (uint32_t i = 1u; i < sizeof(image_leases) / sizeof(image_leases[0]); i++) {
        process_image_lease_t *lease = &image_leases[i];
        if (lease->generation && start < lease->end && lease->base < end)
            return true;
    }
    return false;
}

bool process_image_claim(process_image_t *image, process_image_ownership_t ownership) {
    process_image_lease_t *lease = process_image_lease(ownership);
    if (!lease || !image || image->base != 0 || image->size != 0 || image->ownership != PROCESS_IMAGE_NONE ||
        image->lease_generation != 0) {
        return false;
    }

    bkl_lock();
    process_reap_terminated_impl();
    if (lease->generation != 0 || shell_jit_uses_region(lease->base, lease->end)) {
        bkl_unlock();
        return false;
    }

    lease->next_generation++;
    if (lease->next_generation == 0) {
        lease->next_generation++;
    }
    lease->generation = lease->next_generation;
    lease->owner_pid = 0;
    image->base = lease->base;
    image->size = lease->end - lease->base;
    image->ownership = ownership;
    image->lease_generation = lease->generation;
    serial_printf("[PROCESS] Claimed %s image lease %u\n", lease->name, lease->generation);
    bkl_unlock();
    return true;
}

bool process_external_image_claim(process_image_t *image) {
    return process_image_claim(image, PROCESS_IMAGE_EXTERNAL_LEASE);
}

bool process_compiler_image_claim(process_image_t *image) {
    return process_image_claim(image, PROCESS_IMAGE_COMPILER_LEASE);
}

void process_image_discard(process_image_t *image) {
    if (!image)
        return;

    bkl_lock();
    process_image_lease_t *lease = process_image_lease(image->ownership);
    if (lease && image->lease_generation != 0 && image->base == lease->base &&
        image->size == lease->end - lease->base) {
        if (image->lease_generation == lease->generation && lease->owner_pid == 0) {
            serial_printf("[PROCESS] Cancelled %s image lease %u\n", lease->name,
                          image->lease_generation);
            lease->generation = 0;
        } else {
            serial_printf("[PROCESS] Ignored stale %s image lease %u\n", lease->name,
                          image->lease_generation);
        }
    }
    image->base = 0;
    image->size = 0;
    image->ownership = PROCESS_IMAGE_NONE;
    image->lease_generation = 0;
    bkl_unlock();
}

/*  *  process_exit
 **/
void process_exit(void) {
    bkl_lock();

    uint32_t exit_pid = this_cpu()->current_pid;
    if (exit_pid == 0 || exit_pid == 1) {
        bkl_unlock();
        return;
    }

    process_t *p = &process_table[exit_pid - 1];
    if (p->pid != exit_pid || p->on_cpu != this_cpu()->cpu_id) {
        serial_printf("[PROCESS] Refused inconsistent exit pid=%u on_cpu=%u\n", exit_pid,
                      (uint32_t)p->on_cpu);
        bkl_unlock();
        return;
    }
    serial_printf("[PROCESS] PID %u \"%s\" exiting\n", p->pid, p->name);

    /* Mark terminated but do not free the stack while it is current.  The
     * quiescent reaper owns cleanup after schedule_locked detaches it. */
    p->state = PROCESS_TERMINATED;

    /* Reschedule - never returns.
     * schedule_locked() detaches this CPU immediately before switching.
     * Release BKL before schedule() so schedule() can re-acquire it.*/
    bkl_unlock();
    schedule();
    serial_printf("[EXIT] BUG: schedule returned in process_exit\n");

    /* Should never reach here */
    while (1) {
        __asm__ volatile("hlt");
    }
}

/*  *  process_yield
 **/
void process_yield(void) {
    if (!scheduler_active || this_cpu()->current_pid == 0)
        return;
    extern void kernel_clear_reschedule(void);
    kernel_clear_reschedule(); /* consume the deferred flag */
    schedule();
}

/*  *  process_get_current_pid
 **/
uint32_t process_get_current_pid(void) {
    return this_cpu()->current_pid;
}

/*  *  process_kill
 **/
static void process_kill_expected(uint32_t pid, uint32_t expected_generation) {
    if (pid == 0 || pid == 1) {
        KWARN("Cannot kill PID %u", pid);
        return;
    }

    /* Virtual PIDs 99,98,97... = JIT programs (99 = oldest, descending) */
    if (pid >= 96 && pid <= 99) {
        int jit_count = shell_jit_suspended_count();
        int jit_index = (int)(99 - pid); /* PID 99=index 0, 98=index 1, etc */
        if (jit_index < jit_count) {
            const char *name = shell_jit_suspended_get_name(jit_index);
            serial_printf("[PROCESS] Killing JIT program \"%s\"\n", name);
            print("Killing JIT program: ");
            print(name);
            print("\n");
            shell_jit_program_kill_at(jit_index);
        } else {
            print("No JIT program at PID ");
            print_int(pid);
            print("\n");
        }
        return;
    }

    if (pid > MAX_PROCESSES) {
        KWARN("Invalid PID %u", pid);
        return;
    }

    bkl_lock();

    process_t *p = &process_table[pid - 1];
    if (p->pid == 0 ||
        (expected_generation != 0u && p->lifetime_generation != expected_generation)) {
        bkl_unlock();
        if (expected_generation != 0u) {
            serial_printf("[PROCESS] Delayed kill skipped stale PID %u\n", pid);
        } else {
            KWARN("PID %u does not exist", pid);
        }
        return;
    }

    serial_printf("[PROCESS] Killing PID %u \"%s\"\n", p->pid, p->name);

    if (pid == this_cpu()->current_pid) {
        /* Keep current_pid/on_cpu published until schedule_locked() has
         * switched away from this stack and executable image. */
        p->state = PROCESS_TERMINATED;
        bkl_unlock();
        schedule();
    } else {
        uint8_t target_cpu = p->on_cpu;
        p->state = PROCESS_TERMINATED;
        if (target_cpu != 0xFFu) {
            /* The remote CPU still owns its stack and image.  Its scheduler
             * will detach the PCB; a later reaper performs cleanup. */
            bkl_unlock();
            smp_reschedule((int)target_cpu);
            return;
        }
        (void)process_reclaim_locked(p);
        bkl_unlock();
    }
}

void process_kill(uint32_t pid) {
    process_kill_expected(pid, 0u);
}

uint32_t process_kill_after_ms(uint32_t pid, uint32_t delay_ms) {
    process_delayed_kill_request_t *request;
    uint32_t target_generation;
    uint32_t helper_pid;
    uint32_t wait_for_reuse = pid == 0u ? 1u : 0u;
    if (pid == 0u)
        pid = process_get_current_pid();
    if (pid <= 1u || pid > MAX_PROCESSES)
        return 0u;
    bkl_lock();
    if (process_table[pid - 1u].pid != pid || process_table[pid - 1u].state == PROCESS_TERMINATED) {
        bkl_unlock();
        return 0u;
    }
    target_generation = process_table[pid - 1u].lifetime_generation;
    bkl_unlock();
    request = (process_delayed_kill_request_t *)kmalloc(sizeof(*request));
    if (!request)
        return 0u;
    request->target_pid = pid;
    request->target_generation = target_generation;
    request->delay_ms = delay_ms;
    request->wait_for_reuse = wait_for_reuse;
    helper_pid = process_create_with_arg((void (*)(void))process_delayed_kill_entry, "delayed-kill",
                                         DEFAULT_STACK_SIZE, (uint32_t)request);
    if (helper_pid == 0u) {
        kfree(request);
        return 0u;
    }
    if (wait_for_reuse) {
        serial_printf("[PROCESS] Delayed killer PID %u waiting for PID %u "
                      "reuse\n",
                      helper_pid, pid);
    } else {
        serial_printf("[PROCESS] Delayed killer PID %u targeting PID %u "
                      "after %u ms\n",
                      helper_pid, pid, delay_ms);
    }
    return helper_pid;
}

/*  *  process_get_state - return state of a process by PID
 **/
int process_get_state(uint32_t pid) {
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        if (process_table[i].pid == pid && pid != 0) {
            return (int)process_table[i].state;
        }
    }
    return -1; /* Not found */
}

/*  *  process_list - `ps` shell command
 **/
void process_list(void) {
    process_reap_terminated();

    print("PID  STATE      DOMAIN    NAME\n");
    print("---  ---------  --------  ----------------\n");
    for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
        process_t *p = &process_table[i];
        if (p->pid == 0)
            continue;

        if (p->pid < 10)
            print(" ");
        print_int(p->pid);
        print("   ");

        const char *sname = "UNKNOWN";
        if (p->state <= PROCESS_TERMINATED) {
            sname = state_names[p->state];
        }
        print(sname);

        uint32_t slen = 0;
        while (sname[slen])
            slen++;
        for (uint32_t pad = slen; pad < 11; pad++)
            print(" ");

        {
            const char *dname = process_domain_name(p->domain);
            uint32_t dlen = 0;
            print(dname);
            while (dname[dlen])
                dlen++;
            for (uint32_t pad = dlen; pad < 10; pad++)
                print(" ");
        }

        print(p->name);
        print("\n");
    }
    print("Total: ");
    print_int(process_count);
    print(" process(es)");

    /* Show suspended (minimized) JIT programs */
    int jit_count = shell_jit_suspended_count();
    if (jit_count > 0) {
        print(", ");
        print_int((uint32_t)jit_count);
        print(" JIT program(s)");
    }
    print("\n");

    for (int j = 0; j < jit_count; j++) {
        uint32_t vpid = 99 - (uint32_t)j;
        print_int(vpid);
        print("   SUSPENDED  ");
        print(shell_jit_suspended_get_name(j));
        print(" (JIT)\n");
    }
}

/*  *  process_list_adam - TempleOS-style task tree
 *
 *  Adam is the root task. Every process is a descendant. Group by
 *  domain (kernel/hosted/external). No parent tracking, so the tree
 *  is two levels deep: Adam > domain > process.
 **/
void process_list_adam(void) {
    process_reap_terminated();

    print("+ Adam (pid 1, cupid-os ring 0)\n");

    static const process_domain_t domains[] = {PROCESS_DOMAIN_KERNEL, PROCESS_DOMAIN_HOSTED,
                                               PROCESS_DOMAIN_EXTERNAL};

    for (int d = 0; d < 3; d++) {
        process_domain_t dom = domains[d];
        const char *dname = process_domain_name(dom);

        uint32_t count = 0;
        for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
            process_t *p = &process_table[i];
            if (p->pid == 0 || p->pid == 1)
                continue;
            if (p->domain == dom)
                count++;
        }
        if (count == 0)
            continue;

        print("|-- ");
        print(dname);
        print(" (");
        print_int(count);
        print(")\n");

        for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
            process_t *p = &process_table[i];
            if (p->pid == 0 || p->pid == 1)
                continue;
            if (p->domain != dom)
                continue;

            print("|   `-- [");
            print_int(p->pid);
            print("] ");
            print(p->name);

            const char *sname = "?";
            if (p->state <= PROCESS_TERMINATED) {
                sname = state_names[p->state];
            }
            print(" <");
            print(sname);
            print(">\n");
        }
    }

    int jit_count = shell_jit_suspended_count();
    if (jit_count > 0) {
        print("|-- suspended JIT (");
        print_int((uint32_t)jit_count);
        print(")\n");
        for (int j = 0; j < jit_count; j++) {
            print("|   `-- ");
            print(shell_jit_suspended_get_name(j));
            print("\n");
        }
    }

    print("`-- total: ");
    print_int(process_count);
    print(" task(s) under Adam\n");
}

/*  *  schedule - Round-robin context switch
 *
 *  1. Find the next detached READY process (round-robin).  If none exists,
 *     continue the current process; a CPU with no current process stays in
 *     its AP scheduler loop instead of stealing another CPU's idle stack.
 *  2. If different from current, call the assembly context_switch()
 *     which saves all callee-saved regs + ESP, then switches stack
 *     and jumps to the new process's saved EIP.
 *
 *  When a previously-saved process is rescheduled, context_switch()
 *  jumps to context_switch_resume which pops the saved regs and
 *  returns normally - so schedule() returns to its caller as if
 *  nothing happened.
 **/
/* schedule_locked - called with BKL held (or from context before BKL exists).
 * Does the actual round-robin pick and context switch.*/
static bool schedule_locked(void) {
    if (process_count == 0 || !scheduler_active)
        return false;

    /* Switching while a caller owns an outer critical section would transfer
     * that caller's lock ownership to an unrelated process.  Keep the request
     * pending; the outer bkl_unlock() safe point will retry it. */
    if (this_cpu()->bkl_depth != 1u)
        return false;

    uint32_t cpu_id = this_cpu()->cpu_id;
    if (cpu_id >= SMP_MAX_CPUS)
        return false;

    /* Mark current process as READY (if it's still running) */
    uint32_t cur_pid = this_cpu()->current_pid;
    if (cur_pid != 0 && cur_pid <= MAX_PROCESSES) {
        process_t *current = &process_table[cur_pid - 1];
        if (current->pid != 0 && current->state == PROCESS_RUNNING) {
            current->state = PROCESS_READY;
        }

        /* Stack canary check */
        if (current->stack_base && *(uint32_t *)current->stack_base != STACK_CANARY) {
            serial_printf("[PROCESS] Stack overflow PID %u \"%s\"\n", current->pid, current->name);
            current->state = PROCESS_TERMINATED;
            /* This CPU still owns the current stack.  Cleanup is deferred
             * until the context switch below clears on_cpu. */
        }
    }

    /* Find next READY process (round-robin) */
    process_t *next = NULL;
    bool next_is_cpu_idle = false;
    uint32_t searches = 0;

    while (searches < MAX_PROCESSES) {
        next_schedule_index = (next_schedule_index + 1) % MAX_PROCESSES;
        process_t *candidate = &process_table[next_schedule_index];

        /* Skip the current process - we want a DIFFERENT one */
        if (candidate->pid != 0 && candidate->pid != cur_pid &&
            (candidate->pid != 1u || cpu_id == 0u) && candidate->state == PROCESS_READY &&
            candidate->on_cpu == 0xFFu) {
            next = candidate;
            break;
        }
        searches++;
    }

    /* The current PCB remains owned by this CPU until context_switch saves
     * it.  It is the only non-detached READY process this CPU may select.
     * A terminated/blocked AP task instead targets the CPU-local scheduler
     * context captured on first dispatch; it never steals PID 1's stack. */
    if (!next) {
        if (cur_pid != 0 && cur_pid <= MAX_PROCESSES) {
            process_t *current = &process_table[cur_pid - 1];
            if (current->pid == cur_pid && current->state == PROCESS_READY &&
                current->on_cpu == (uint8_t)cpu_id) {
                next = current;
            }
        }
        if (!next && cur_pid != 0u && cpu_idle_context_valid[cpu_id]) {
            next = &cpu_idle_contexts[cpu_id];
            next_is_cpu_idle = true;
        }
        if (!next)
            return false;
    }

    /* Same process - just mark running and return */
    if (!next_is_cpu_idle && next->pid == cur_pid && cur_pid != 0) {
        next->state = PROCESS_RUNNING;
        next->on_cpu = (uint8_t)cpu_id;
        return false;
    }

    /* Perform context switch */
    uint32_t old_pid = cur_pid;
    this_cpu()->current_pid = next_is_cpu_idle ? 0u : next->pid;
    if (!next_is_cpu_idle) {
        next->state = PROCESS_RUNNING;
        next->last_cpu = (uint8_t)cpu_id;
        next->on_cpu = (uint8_t)cpu_id;
    }

    /* context_switch(old_proc, new_proc):
     *   - pushes callee-saved regs on current stack
     *   - fxsaves SSE/x87 state into old_proc->fp_state
     *   - stores current ESP into old_proc->context.esp
     *   - loads ESP from new_proc->context.esp
     *   - fxrstors new_proc->fp_state
     *   - jumps to new_proc->context.eip
     *
     * For a previously-saved process, new_proc->context.eip =
     * context_switch_resume (we seed it below before switching).
     * A new process starts in process_entry_trampoline with an aligned
     * initial frame prepared by process_create_common_locked.
     *
     * context_switch never returns normally - when THIS process is
     * later resumed, context_switch_resume pops the saved regs and
     * does `ret`, returning us right here.*/

    if (old_pid != 0 && old_pid <= MAX_PROCESSES) {
        process_t *old = &process_table[old_pid - 1];
        /* Quiescence publication: after this point the old PCB may be reaped,
         * but the BKL prevents cleanup until context_switch has saved it and
         * transferred execution to the next stack. */
        old->on_cpu = 0xFFu;
        /* Seed the old PCB's resume EIP so its next FXRSTOR+jmp
         * lands in context_switch_resume.*/
        uint32_t resume_eflags = bkl_context_switch_eflags();
        old->context.eip = (uint32_t)context_switch_resume;
        old->context.eflags = resume_eflags;
        context_switch(old, next, resume_eflags);
        /* We resume here when rescheduled.  Assembly already released the
         * scheduler's acquisition on the target stack and restored this
         * caller's IF, so schedule() must not unlock a second time. */
    } else {
        /* Capture this CPU's scheduler/idle stack as a real resume target.
         * APs enter here from ap_main_c with current_pid == 0; a task that
         * later terminates on this CPU can hand back to the captured context
         * and make its own stack quiescent. */
        process_t *idle_context = &cpu_idle_contexts[cpu_id];
        uint32_t resume_eflags = bkl_context_switch_eflags();
        idle_context->context.eip = (uint32_t)context_switch_resume;
        idle_context->context.eflags = resume_eflags;
        cpu_idle_context_valid[cpu_id] = true;
        context_switch(idle_context, next, resume_eflags);
        /* We resume here after a task hands back to this CPU's idle stack. */
    }
    return true;
}

void schedule(void) {
    per_cpu_t *cpu = this_cpu();
    if (percpu_in_interrupt(cpu)) {
        if (scheduler_active) {
            percpu_request_reschedule(cpu);
        }
        return;
    }
    bkl_lock();
    if (cpu->bkl_depth == 1u) {
        (void)percpu_take_reschedule(cpu);
        process_reap_terminated_impl();
    } else if (scheduler_active) {
        /* A direct yield/schedule inside an outer critical section cannot
         * switch safely.  Convert it to the same CPU-local request used by a
         * remote IPI so the outer unlock performs the switch, rather than
         * silently losing the caller's request. */
        percpu_request_reschedule(cpu);
    }
    if (!schedule_locked()) {
        bkl_unlock();
    }
}

void process_reschedule_if_pending(void) {
    per_cpu_t *cpu = this_cpu();
    if (!scheduler_active || !percpu_reschedule_is_pending(cpu) || percpu_in_interrupt(cpu) ||
        bkl_held_by_this_cpu()) {
        return;
    }
    if (percpu_take_reschedule(cpu)) {
        schedule();
    }
}

/*  *  Utility queries
 **/
bool process_is_active(void) {
    return scheduler_active;
}

uint32_t process_get_count(void) {
    process_reap_terminated();
    {
        uint32_t live_count = 0;
        for (uint32_t i = 0; i < MAX_PROCESSES; i++) {
            if (process_table[i].pid != 0 && process_table[i].state != PROCESS_TERMINATED) {
                live_count++;
            }
        }
        return live_count;
    }
}

void process_start_scheduler(void) {
    scheduler_active = true;
    KINFO("Scheduler started (%u processes)", process_count);
}

/*  *  process_register_current - Register the already-running thread
 *
 *  Used to add the kernel main thread (desktop loop) to the process
 *  table so the scheduler can properly save and restore its context.
 *  Does NOT allocate a stack - the kernel stack is managed externally.
 **/
uint32_t process_register_current(const char *name) {
    process_reap_terminated();

    if (process_count >= MAX_PROCESSES) {
        KWARN("process_register_current: table full");
        return 0;
    }

    uint32_t slot = find_free_slot();
    if (slot >= MAX_PROCESSES) {
        KWARN("process_register_current: no free slot");
        return 0;
    }

    process_t *p = &process_table[slot];
    memset(p, 0, sizeof(process_t));

    p->pid = slot + 1;
    p->state = PROCESS_RUNNING;
    p->stack_base = NULL; /* We don't own this stack */
    p->stack_size = 0;
    p->domain = PROCESS_DOMAIN_KERNEL;

    if (name) {
        uint32_t i = 0;
        while (name[i] && i < PROCESS_NAME_LEN - 1) {
            p->name[i] = name[i];
            i++;
        }
        p->name[i] = '\0';
    }

    p->on_cpu = (uint8_t)this_cpu()->cpu_id;
    p->last_cpu = (uint8_t)this_cpu()->cpu_id;
    process_count++;
    this_cpu()->current_pid = p->pid;

    /* Seed fp_state with current FPU snapshot so the first context
     * switch away from this thread has a valid image to restore.*/
    __asm__ volatile("fxsave (%0)" : : "r"(p->fp_state) : "memory");

    serial_printf("[PROCESS] Registered current thread as PID %u \"%s\"\n", p->pid, p->name);

    return p->pid;
}

const char *process_domain_name(process_domain_t domain) {
    if (domain > PROCESS_DOMAIN_EXTERNAL) {
        return domain_names[PROCESS_DOMAIN_KERNEL];
    }
    return domain_names[domain];
}

process_park_result_t process_park_jit_owner(uint32_t pid) {
    if (!bkl_held_by_this_cpu() || !scheduler_active || pid <= 1u || pid > MAX_PROCESSES ||
        pid == this_cpu()->current_pid)
        return PROCESS_PARK_REJECTED;
    process_t *p = &process_table[pid - 1u];
    if (p->pid != pid || p->state == PROCESS_TERMINATED)
        return PROCESS_PARK_REJECTED;
    if (p->state != PROCESS_BLOCKED) {
        p->state = PROCESS_BLOCKED;
        if (p->on_cpu != 0xFFu)
            smp_reschedule((int)p->on_cpu);
    }
    return p->on_cpu == 0xFFu ? PROCESS_PARK_DETACHED : PROCESS_PARK_PENDING;
}

void process_unblock(uint32_t pid) {
    if (pid == 0 || pid > MAX_PROCESSES)
        return;
    bkl_lock();
    process_t *p = &process_table[pid - 1];
    if (p->pid == pid && p->state == PROCESS_BLOCKED) {
        p->state = p->on_cpu == 0xFFu ? PROCESS_READY : PROCESS_RUNNING;
    }
    bkl_unlock();
}
