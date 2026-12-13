/**
 * @file stdbool.h
 * @brief Tell Doom that Boolean types are already available.
 *
 * The compatibility include brings in the kernel definitions, so doomtype.h
 * can skip its own Boolean declarations.
 */
#ifndef _STDBOOL_H
#define _STDBOOL_H
#define __bool_true_false_are_defined 1
/* bool/true/false come from kernel/types.h via dglibc_compat.h */
#endif
