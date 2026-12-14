/**
 * @file elf32_oracle.cc
 * @brief Supply symbol references for ELF32 reader tests.
 *
 * A function combines common and external data with a call to a weak
 * definition.
 */

int common_value;
extern int external_value;

__attribute__((weak)) int weak_function(void) { return 5; }

int use_values(void) {
  return common_value + external_value + weak_function();
}
