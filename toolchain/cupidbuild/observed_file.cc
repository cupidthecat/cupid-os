/**
 * @file observed_file.cc
 * @brief Read bounded inputs and hash the bytes CupidBuild will use.
 *
 * Seed checks, SDK builds and object receipts share the same 64 MiB limit.
 * Text manifests use lowercase hexadecimal for the 32-byte digest.
 */
#include "observed_file.h"
#include <stdio.h>

void cupidbuild_hex(const unsigned char *digest, char *out) {
    static const char digits[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < 32; i++) {
        out[2*i] = digits[digest[i] >> 4];
        out[2*i+1] = digits[digest[i] & 15];
    }
    out[64] = 0;
}

int cupidbuild_capture(cupidbuild_host_observer_t *owner, const char *name, cupidbuild_file_t *f) {
    uint64_t length;
    if (!cupidbuild_host_observer_file(owner, name, 64u*1024u*1024u, &f->bytes, &length)) {
        fprintf(stderr, "Cannot capture %s: %s\n", name, cupidbuild_host_observer_error(owner));
        return 0;
    }
    f->size = (size_t)length;
    cupidbuild_host_sha256_bytes(f->bytes, f->size, f->digest);
    return 1;
}
