/**
 * @file object_receipt.h
 * @brief Plan or record reuse of host-built objects, kernel products and images.
 *
 * Pass NULL to print the input key and verified object paths. Pass that
 * key after compiling to publish a receipt if the inputs still match.
 */
#ifndef CUPIDBUILD_OBJECT_RECEIPT_H
#define CUPIDBUILD_OBJECT_RECEIPT_H

#include "cupidbuild_host.h"

typedef enum {
    CUPID_RECEIPT_OBJECTS,
    CUPID_RECEIPT_KERNEL,
    CUPID_RECEIPT_IMAGE
} cupidbuild_receipt_mode_t;

int cupidbuild_object_receipt(const char *root, cupidbuild_host_observer_t *checkout,
                              const char *expected, cupidbuild_receipt_mode_t mode);

#endif
