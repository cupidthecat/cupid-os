/**
 * @file object_receipt.h
 * @brief Plan or record kernel object reuse for the host build.
 *
 * Pass NULL to print the input key and verified object paths. Pass that
 * key after compiling to publish a receipt if the inputs still match.
 */
#ifndef CUPIDBUILD_OBJECT_RECEIPT_H
#define CUPIDBUILD_OBJECT_RECEIPT_H

#include "cupidbuild_host.h"

int cupidbuild_object_receipt(const char *root, cupidbuild_host_observer_t *checkout,
                              const char *expected);

#endif
