/**
 * @file native_utf8_argv_contract.cc
 * @brief Echo the arguments passed through the Windows UTF-8 entry point.
 *
 * Skip the program name and print each converted argument on its own line.
 * The exit code of 17 lets the caller check that the wrapper forwards it.
 */

#include <stdio.h>
int cupid_tool_utf8_main(int argc, char **argv);

int cupid_tool_utf8_main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; i++)
        puts(argv[i]);
    return 17;
}
