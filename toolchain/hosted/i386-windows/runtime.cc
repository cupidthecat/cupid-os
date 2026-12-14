/**
 * @file runtime.cc
 * @brief Build the shared i386 runtime for Windows.
 *
 * The platform switch selects Windows services when compiling the common
 * runtime implementation.
 */

#define CUPID_RUNTIME_WINDOWS 1
#include "../i386-linux/runtime.cc"
