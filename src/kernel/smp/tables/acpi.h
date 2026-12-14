/**
 * @file acpi.h
 * @brief Declare the ACPI fallback for multiprocessor discovery.
 *
 * Startup calls acpi_discover when the Intel MP tables are missing or list
 * fewer than two CPUs. A successful scan populates the shared processor and
 * interrupt tables.
 */

#ifndef ACPI_H
#define ACPI_H

#include "types.h"

bool acpi_discover(void);

#endif
