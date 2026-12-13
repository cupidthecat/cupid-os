/**
 * @file woff2.cc
 * @brief Decline unsupported WOFF2 font data.
 *
 * The stub returns a null pointer so font selection can try another source.
 * WOFF2 would require Brotli decompression and reconstruction of transformed
 * tables. See https://www.w3.org/TR/WOFF2/ for the container layout.
 */

char *woff2_unwrap(char *src, int src_len, int *out_len) {
    (void)src;
    (void)src_len;
    (void)out_len;
    /* Brotli not yet linked into the kernel; let the caller fall over to
     * the next URL in the @font-face src list.*/
    return (char *)0;
}
