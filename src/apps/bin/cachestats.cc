/**
 * @file cachestats.cc
 * @brief Display block cache statistics.
 *
 * The command invokes the kernel statistics printer for the shared disk
 * cache.
 */
void main() {
    blockcache_stats();
}
