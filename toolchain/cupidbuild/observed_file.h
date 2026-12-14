/**
 * @file observed_file.h
 * @brief Describe file bytes and their SHA-256 digest for hosted CupidBuild.
 *
 * The caller owns the returned bytes. Keep the observer open to check
 * that the file still matches before publishing a result.
 */
#ifndef CUPIDBUILD_OBSERVED_FILE_H
#define CUPIDBUILD_OBSERVED_FILE_H

#include "cupidbuild_host.h"

typedef struct {
    unsigned char *bytes;
    size_t size;
    unsigned char digest[32];
} cupidbuild_file_t;

int cupidbuild_capture(cupidbuild_host_observer_t *owner, const char *name, cupidbuild_file_t *f);
void cupidbuild_hex(const unsigned char *digest, char *out);

#endif
