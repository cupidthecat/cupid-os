/**
 * @file hello.cc
 * @brief Print a greeting and the current process details.
 *
 * After installing the syscall table, the example reads the process ID,
 * system uptime and shell working directory, then exits.
 */

#include "../cupid.h"

void _start(cupid_syscall_table_t *sys) {
    cupid_init(sys);

    print("Hello from an ELF program!\n");
    print("  PID: ");
    print_int(getpid());
    print("\n");
    print("  Uptime: ");
    print_int(uptime_ms());
    print(" ms\n");
    print("  CWD: ");
    print(shell_get_cwd());
    print("\n");

    exit();
}
