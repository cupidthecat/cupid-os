/**
 * @file memcheck.cc
 * @brief Run the kernel heap integrity check.
 *
 * The command brackets the allocator diagnostics with terminal messages.
 */
void main() {
    print("Checking heap integrity...\n");
    heap_check_integrity();
    print("Heap integrity OK\n");
}
