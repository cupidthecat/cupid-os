/**
 * @file tls_ca_bundle.cc
 * @brief Supply an empty fallback for the TLS trust store.
 *
 * The generated CA bundle object overrides these weak definitions when
 * linked into the kernel.
 */

#include "x509_chain.h"

/* Weak default: empty bundle. Linking `tls_ca_bundle_data.o` supplies
 * the tracked strong definitions. */
__attribute__((weak)) const ca_root_t TLS_CA_BUNDLE[1] = {{0, 0, 0}};
__attribute__((weak)) const uint32_t TLS_CA_BUNDLE_COUNT = 0u;
