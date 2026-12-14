/**
 * @file unistd.h
 * @brief Declare working directory lookup.
 *
 * Hosted callers supply storage and its capacity to getcwd.
 */

#ifndef CUPID_HOSTED_I386_LINUX_UNISTD_H
#define CUPID_HOSTED_I386_LINUX_UNISTD_H

#include <cupid_host_abi.h>

char *getcwd(char *destination, size_t capacity);

#endif
