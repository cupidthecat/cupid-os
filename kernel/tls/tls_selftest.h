#ifndef CUPID_TLS_SELFTEST_H
#define CUPID_TLS_SELFTEST_H

/* Independent boot checks. A mismatch panics the kernel. */
void tls_selftest_primitives(void);
void tls_selftest_p256(void);
void tls_selftest_ecdsa(void);

#endif
