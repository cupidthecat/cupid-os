// help:yield - yield the CPU
// help:Usage: yield
// help:Voluntarily yields the CPU to allow other processes to run. Useful for
/**
 * @file yield.cc
 * @brief Yield the processor.
 *
 * The command prints a message before calling the scheduler yield hook.
 */

void main() {
    println("Yielding CPU...");
    yield();
}
