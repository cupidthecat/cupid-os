/**
 * @file stdlib.h
 * @brief Declare hosted storage and conversion functions.
 *
 * The runtime supplies heap management and unsigned integer parsing for tool
 * programs.
 */

#ifndef CUPID_HOSTED_I386_LINUX_STDLIB_H
#define CUPID_HOSTED_I386_LINUX_STDLIB_H

#include <cupid_host_abi.h>

void *malloc(size_t bytes);
void *calloc(size_t count, size_t bytes);
void *realloc(void *allocation, size_t bytes);
void free(void *allocation);
unsigned long long strtoull(const char *text, char **end, int base);

#endif
