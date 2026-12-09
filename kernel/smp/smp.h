/**
 * @file smp.h
 * @brief Declare multiprocessor startup and interprocessor calls.
 */

#ifndef SMP_H
#define SMP_H

#include "types.h"
#include "percpu.h"

void smp_init(void);
void smp_init_ipi(void);
/* The BSP can start a task on an idle secondary CPU before scheduling begins. */
bool smp_start_boot_task(int cpu, void (*entry)(void));
void smp_wait_boot_tasks(void);
void smp_reschedule(int cpu_id);
void smp_halt_others(void);
int  smp_call_on_cpu(int cpu_id, void (*fn)(void*), void *arg);
void smp_atomic_inc(uint32_t *p);

#endif
