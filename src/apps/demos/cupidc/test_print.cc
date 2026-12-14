// help: Test print_int function
// help: Usage: test_print

/**
 * @file test_print.cc
 * @brief Exercise integer printing.
 *
 * The demo interleaves labels and decimal values for visual inspection.
 */

void main() {
    println("Testing print_int:");
    print("Number 123: ");
    print_int(123);
    print("\n");

    print("Number 0: ");
    print_int(0);
    print("\n");

    print("Number 42: ");
    print_int(42);
    print("\n");
}
