/**
 * @file process.h
 * @brief Define process records and the kernel scheduling interface.
 *
 * Each slot holds the saved CPU context, stack and executable image
 * ownership for one ring 0 task. The table has room for 32 tasks
 * sharing one address space. PID 1 is the boot processor's idle task.
 *
 * The assembly switch reads register and floating-point state at fixed
 * offsets. Keep the layout in sync with the assertions in process.cc.
 *
 * Callers can start tasks, yield, request termination and wait for a
 * parked JIT owner to leave its CPU before copying its state.
 */

#ifndef PROCESS_H
#define PROCESS_H

#include "types.h"

#define MAX_PROCESSES       32
#define DEFAULT_STACK_SIZE  32768     /* 32KB per process */
#define PROCESS_NAME_LEN    32

/* Shell CupidC compiles and runs on the calling process's stack. */
#define CUPIDC_RUNTIME_STACK_SIZE (4u * 1024u * 1024u)

#define STACK_CANARY        0xDEADC0DE

typedef enum {
    PROCESS_READY = 0,       /* Ready to run */
    PROCESS_RUNNING,         /* Currently executing on CPU */
    PROCESS_BLOCKED,         /* Waiting for event (future use) */
    PROCESS_TERMINATED       /* Exited, slot can be reclaimed */
} process_state_t;

typedef enum {
    PROCESS_DOMAIN_KERNEL = 0,   /* Kernel-owned thread / service */
    PROCESS_DOMAIN_HOSTED,       /* Hosted in-kernel app/runtime */
    PROCESS_DOMAIN_EXTERNAL      /* ELF/CUPD program via loader */
} process_domain_t;

typedef enum {
    PROCESS_IMAGE_NONE = 0,
    PROCESS_IMAGE_CUPIDC_LEASE,
    PROCESS_IMAGE_EXTERNAL_LEASE,
    PROCESS_IMAGE_COMPILER_LEASE,
    PROCESS_IMAGE_CUPIDASM_LEASE
} process_image_ownership_t;

/* A process image descriptor is consumed only after successful process
 * creation.  An external lease generation is opaque to callers. */
typedef struct {
    uint32_t                  base;
    uint32_t                  size;
    process_image_ownership_t ownership;
    uint32_t                  lease_generation;
} process_image_t;

typedef struct {
    uint32_t eax, ebx, ecx, edx;
    uint32_t esi, edi, esp, ebp;
    uint32_t eip, eflags;
    uint32_t cs, ds, es, fs, gs, ss;
} cpu_context_t;

typedef struct {
    uint32_t         pid;                     /* 1-32, 0 = unused */
    process_state_t  state;                   /* Current state */
    cpu_context_t    context;                 /* Saved CPU registers */
    uint8_t          fp_state[512] __attribute__((aligned(16)));
                                              /* FXSAVE/FXRSTOR area */
    void            *stack_base;              /* Bottom of stack mem */
    uint32_t         stack_size;              /* Stack size in bytes */
    uint32_t         image_base;              /* Owned image range start */
    uint32_t         image_size;              /* Owned image range size */
    process_image_ownership_t image_ownership; /* Image cleanup policy */
    uint32_t         image_lease_generation;  /* External lease identity */
    process_domain_t domain;                  /* Execution domain */
    char             name[PROCESS_NAME_LEN];  /* Human-readable name */
    uint8_t          on_cpu;   /* 0..31 = CPU currently running this process;
                                * 0xFFu = detached and safe to reap when
                                * state is PROCESS_TERMINATED */
    uint8_t          last_cpu; /* last CPU that ran this process */
    uint32_t         lifetime_generation; /* Changes on every slot reuse */
} process_t;


/**
 * process_init - Initialize the process subsystem
 *
 * Creates the idle process (PID 1) and sets up internal state.
 * Must be called once during kernel boot before enabling the scheduler.
*/
void process_init(void);

/**
 * process_create - Spawn a new kernel thread
 *
 * @entry_point: function to run as the process body
 * @name:        human-readable name (shown by `ps`)
 * @stack_size:  stack allocation in bytes (use DEFAULT_STACK_SIZE)
 *
 * Returns the new PID (2-32) on success, or 0 on failure.
*/
uint32_t process_create(void (*entry_point)(void),
                        const char *name,
                        uint32_t stack_size);

uint32_t process_create_ex(void (*entry_point)(void),
                           const char *name,
                           uint32_t stack_size,
                           process_domain_t domain);

/**
 * process_create_with_arg - Spawn a new kernel thread with one argument
 *
 * Like process_create, but pushes `arg` onto the stack so the entry
 * function can receive it as its first parameter.  Image-owning loaders use
 * process_create_with_arg_image_ex so metadata is published atomically.
 *
 * @entry_point: function to run (cast to void(*)(void) but actually
 *               takes one uint32_t argument)
 * @name:        human-readable name
 * @stack_size:  stack allocation in bytes
 * @arg:         32-bit argument pushed onto the stack
 *
 * Returns the new PID (2-32) on success, or 0 on failure.
*/
uint32_t process_create_with_arg(void (*entry_point)(void),
                                 const char *name,
                                 uint32_t stack_size,
                                 uint32_t arg);

uint32_t process_create_with_arg_ex(void (*entry_point)(void),
                                    const char *name,
                                    uint32_t stack_size,
                                    uint32_t arg,
                                    process_domain_t domain);

/**
 * process_create_with_arg_image_ex - Spawn with atomically-published image
 * ownership metadata
 *
 * On success, the descriptor is consumed and reset to PROCESS_IMAGE_NONE in
 * the same BKL critical section that publishes the READY process.  On failure,
 * the caller retains the descriptor and must pass it to process_image_discard.
 */
uint32_t process_create_with_arg_image_ex(void (*entry_point)(void),
                                          const char *name,
                                          uint32_t stack_size,
                                          uint32_t arg,
                                          process_domain_t domain,
                                          process_image_t *image);

/**
 * process_external_image_claim - Try to acquire the fixed external ELF arena
 *
 * On success, initializes image with the permanent arena and an exclusive
 * lease.  The descriptor must be consumed by process creation or discarded.
 */
bool process_image_claim(process_image_t *image, process_image_ownership_t ownership);
/* The JIT checks both ranges while holding the BKL before publishing its frame. */
bool process_runtime_image_busy(uint32_t start, uint32_t end);
bool process_external_image_claim(process_image_t *image);
bool process_compiler_image_claim(process_image_t *image);

/* These callbacks belong to the standalone compiler's syscall table. */
void *process_compiler_allocate(size_t size);
void process_compiler_release(void *pointer);

/**
 * process_image_discard - Release an unconsumed image descriptor
 *
 * Cancels an external lease.  Permanent images require no cleanup.  The
 * descriptor is reset on return.
 */
void process_image_discard(process_image_t *image);

/**
 * process_exit - Terminate the currently running process
 *
 * Marks the process terminated and immediately reschedules.  Stack/image
 * cleanup is deferred until the scheduler has detached the owning CPU and a
 * quiescent reaper reclaims the slot.  Never returns.  Cannot exit PID 1.
*/
void process_exit(void);

/**
 * process_yield - Voluntarily give up the CPU
 *
 * Request a switch. The scheduler can select the current task again.
*/
void process_yield(void);

/**
 * process_get_current_pid - Get the PID of the running process
*/
uint32_t process_get_current_pid(void);

/**
 * process_kill - Terminate a process by PID
 *
 * Marks the target terminated and reschedules if it is currently running.
 * Cleanup is immediate only for a target already detached from every CPU;
 * otherwise the quiescent reaper performs it later.  Cannot kill PID 1.
*/
void process_kill(uint32_t pid);

/**
 * process_kill_after_ms - Schedule a foreign kernel helper to kill a PID
 *
 * The target can arm the foreign helper after acquiring graphics ownership,
 * so teardown does not depend on Desktop input. An explicit PID is killed
 * after delay_ms. PID zero selects the current process and makes the helper
 * wait until that PID slot is reused, then exercise the stale-generation
 * rejection without killing the replacement. Returns the helper PID, or zero
 * when the request cannot be scheduled.
 */
uint32_t process_kill_after_ms(uint32_t pid, uint32_t delay_ms);

/**
 * process_get_state - Get the state of a process by PID
 *
 * Returns the process_state_t for the given PID, or -1 if the PID
 * does not refer to an active process slot.
*/
int process_get_state(uint32_t pid);

/**
 * process_list - Print all processes (used by `ps` shell command)
*/
void process_list(void);

/**
 * process_list_adam - Print TempleOS-style Adam task tree
 *
 * Root = Adam (idle, PID 1). Children grouped by domain
 * (kernel/hosted/external). Used by `adam` shell command.
*/
void process_list_adam(void);

/**
 * schedule - Select and switch to the next READY process
 *
 * IRQ0 requests a switch for the next safe point. A process can
 * also call process_yield or process_exit to give up the CPU.
 *
 * Uses round-robin scheduling over detached READY PCBs.  PID 1 is the BSP
 * fallback; APs capture their own PID-less scheduler context so a terminating
 * task can detach without sharing an idle stack between CPUs.
 * Calls made from generic interrupt context are deferred until the common
 * stub has completed the handler and acknowledged the interrupt.
*/
void schedule(void);

/**
 * process_reschedule_if_pending - Consume a CPU-local remote request
 *
 * Switches immediately when the scheduler is active and this CPU is outside
 * a BKL critical section.  Otherwise the request remains pending for the
 * outer BKL release or a later safe point.
 */
void process_reschedule_if_pending(void);

/**
 * process_is_active - Returns true if the scheduler is running
*/
bool process_is_active(void);

/**
 * process_get_count - Returns the number of active processes
*/
uint32_t process_get_count(void);

/**
 * process_start_scheduler - Activate preemptive scheduling
 *
 * Call after registering the current thread. Timer callbacks can then
 * request a switch for the desktop or idle loop to handle.
*/
void process_start_scheduler(void);

/**
 * process_register_current - Register the currently running thread
 *
 * Adds the calling thread (e.g. the kernel main / desktop loop) to
 * the process table so the scheduler can save and restore its context.
 * Does NOT allocate a new stack - uses the existing kernel stack.
 *
 * @name: human-readable name (e.g. "desktop")
 * Returns: the assigned PID, or 0 on failure.
*/
uint32_t process_register_current(const char *name);

/* Called with the scheduler lock held. A remote owner becomes safe to copy
 * only after its CPU has switched to another stack. */
typedef enum {
    PROCESS_PARK_REJECTED,
    PROCESS_PARK_PENDING,
    PROCESS_PARK_DETACHED
} process_park_result_t;
process_park_result_t process_park_jit_owner(uint32_t pid);

/* Resume a parked owner, including cancellation before its CPU detaches. */
void process_unblock(uint32_t pid);

const char *process_domain_name(process_domain_t domain);

#endif /* PROCESS_H */
