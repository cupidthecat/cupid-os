/**
 * @file tls_selftest.h
 * @brief Declare TLS cryptographic self-tests.
 *
 * The tests cover symmetric primitives, P-256 arithmetic and ECDSA.
 */

#ifndef CUPID_TLS_SELFTEST_H
#define CUPID_TLS_SELFTEST_H

/* Independent boot checks. A mismatch panics the kernel. */
void tls_selftest_primitives(void);
void tls_selftest_p256(void);
void tls_selftest_ecdsa(void);

#endif
