/**
 * @file blockcache.h
 * @brief Cache 512-byte sectors for a block device.
 *
 * The cache tracks dirty sectors, last access times and writeback counts.
 * The guard coordinates updates with HomeFS publication. Callers can
 * request a flush or schedule periodic writeback.
 */

#ifndef BLOCKCACHE_H
#define BLOCKCACHE_H

#include "types.h"
#include "blockdev.h"
#include "isr.h"

#define CACHE_SIZE 64
#define SECTOR_SIZE 512

typedef struct {
    uint32_t lba;
    uint8_t valid;
    uint8_t dirty;
    uint32_t last_access;
    uint8_t data[SECTOR_SIZE];
} cache_entry_t;

typedef struct {
    cache_entry_t* entries;
    block_device_t* device;
    uint32_t hits;
    uint32_t misses;
    uint32_t evictions;
    uint32_t writebacks;
} block_cache_t;

/* Synchronize changes to the cache and its HomeFS publication state. */
bool blockcache_guard_enter(void);
void blockcache_guard_leave(bool locked);

int blockcache_init(block_device_t* device);
int blockcache_read(uint32_t lba, void* buffer);
int blockcache_write(uint32_t lba, const void* buffer);
/* Read and update little-endian fields without copying a cached sector. */
int blockcache_read_le16(uint32_t lba, uint32_t offset, uint16_t *value);
int blockcache_write_le16(uint32_t lba, uint32_t offset, uint16_t value);
/* Stream whole sectors without displacing unrelated metadata. */
int blockcache_read_run(uint32_t lba, uint32_t sectors, void *buffer);
int blockcache_write_run(uint32_t lba, uint32_t sectors, const void *buffer);
int blockcache_flush_all(void);
void blockcache_periodic_flush(struct registers* r, uint32_t channel);
int blockcache_sync(void);
int blockcache_failure_selftest(void);
void blockcache_stats(void);
void blockcache_set_output(void (*print_fn)(const char*), void (*print_int_fn)(uint32_t));

#endif
