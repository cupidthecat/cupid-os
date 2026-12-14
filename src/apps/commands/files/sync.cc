/**
 * @file sync.cc
 * @brief Flush the block cache.
 *
 * The program requests synchronization of pending writes and prints a status
 * message.
 */
void main() {
    blockcache_sync();
    print("Cache flushed to disk\n");
}
