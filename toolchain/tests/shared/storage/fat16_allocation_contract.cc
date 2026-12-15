/**
 * @file fat16_allocation_contract.cc
 * @brief Check production FAT16 allocation and reads with controlled sectors.
 *
 * The fixture supplies disk contents to the filesystem code and verifies
 * file access.
 */
/* The include contains the allocator and file reader from fat16.cc. */
/* The Windows native oracle has a compiler-provided size_t. The kernel's
 * unrelated typedef is unused here and keeps a private name in this caller. */
#define size_t cupid_fat_size_t
#include "fat16.h"
#undef size_t
#include <string.h>
extern int printf(const char *, ...);

static fat16_fs_t fs;
static uint16_t tables[2][65536];
static uint32_t reads, writes, failed_read, failed_write;
static uint32_t outside_reads;
static int file_read_case;

static void print(const char *text) {
    (void)text;
}

static void serial_printf(const char *text, ...) {
    (void)text;
}

static int blockcache_read(uint32_t lba, void *buffer) {
    unsigned char *out = (unsigned char *)buffer;
    const unsigned char *in;
    uint32_t i;
    if (file_read_case && lba >= fs.data_start) {
        uint32_t sector = lba - fs.data_start;
        uint16_t cluster = (uint16_t)(2u + sector / fs.sectors_per_cluster);
        for (i = 0u; i < 512u; i++)
            out[i] = (unsigned char)((cluster >> 8u) + cluster + (sector & 7u) + i);
        return 0;
    }
    reads++;
    if (failed_read == reads)
        return -1;
    if (lba < fs.fat_start || lba >= fs.fat_start + (uint32_t)fs.num_fats * fs.sectors_per_fat) {
        outside_reads++;
        return -1;
    }
    in = (const unsigned char *)tables[(lba - fs.fat_start) / fs.sectors_per_fat] +
         ((lba - fs.fat_start) % fs.sectors_per_fat) * 512u;
    for (i = 0; i < 512u; i++)
        out[i] = in[i];
    return 0;
}

static int blockcache_read_run(uint32_t lba, uint32_t sectors, void *buffer) {
    uint32_t i;
    for (i = 0; i < sectors; i++)
        if (blockcache_read(lba + i, (unsigned char *)buffer + i * 512u) != 0)
            return -1;
    return 0;
}

static int blockcache_write(uint32_t lba, const void *buffer) {
    unsigned char *out;
    const unsigned char *in = (const unsigned char *)buffer;
    uint32_t i;
    writes++;
    if (failed_write == writes)
        return -1;
    if (lba < fs.fat_start || lba >= fs.fat_start + (uint32_t)fs.num_fats * fs.sectors_per_fat)
        return -1;
    out = (unsigned char *)tables[(lba - fs.fat_start) / fs.sectors_per_fat] +
          ((lba - fs.fat_start) % fs.sectors_per_fat) * 512u;
    for (i = 0; i < 512u; i++)
        out[i] = in[i];
    return 0;
}

static int blockcache_read_le16(uint32_t lba, uint32_t offset, uint16_t *value) {
    uint8_t buf[512];
    if (offset > 510u || blockcache_read(lba, buf)) return -1;
    memcpy(value, buf + offset, 2);
    return 0;
}
static int blockcache_write_le16(uint32_t lba, uint32_t offset, uint16_t value) {
    uint8_t buf[512];
    if (offset > 510u || blockcache_read(lba, buf)) return -1;
    memcpy(buf + offset, &value, 2);
    return blockcache_write(lba, buf);
}

#include "fat16_allocation_source.inc"

static void prepare(uint32_t used, uint32_t clusters) {
    uint32_t i, copy;
    for (copy = 0; copy < 2u; copy++)
        for (i = 0; i < 65536u; i++)
            tables[copy][i] = i < used ? FAT16_EOC_MAX : FAT16_FREE;
    fs.fat_start = 1u;
    fs.bytes_per_sector = 512u;
    fs.sectors_per_cluster = 8u;
    fs.reserved_sectors = 1u;
    fs.num_fats = 2u;
    fs.sectors_per_fat = 128u;
    fs.root_dir_entries = 512u;
    fs.total_sectors = 1u + 256u + 32u + clusters * 8u;
    if (clusters > 32766u) {
        fs.sectors_per_cluster = 1u;
        fs.sectors_per_fat = 256u;
        fs.total_sectors = 1u + 512u + 32u + clusters;
    }
    reads = writes = failed_read = failed_write = outside_reads = 0u;
}

static uint16_t allocate_first(void) {
    uint32_t cursor = 2u;
    return fat16_alloc_cluster(&cursor);
}

static int allocated_from(uint16_t expected, uint32_t *cursor) {
    uint16_t result = fat16_alloc_cluster(cursor);
    return result == expected && tables[0][expected] == FAT16_EOC_MAX &&
           tables[1][expected] == FAT16_EOC_MAX && outside_reads == 0u &&
           *cursor == (uint32_t)expected + 1u;
}

static int allocated(uint16_t expected) {
    uint32_t cursor = 2u;
    return allocated_from(expected, &cursor);
}

static int rejected_geometry(uint32_t mode) {
    prepare(2u, 15000u);
    if (mode == 0u)
        fs.bytes_per_sector = 0u;
    if (mode == 1u)
        fs.bytes_per_sector = 256u;
    if (mode == 2u)
        fs.sectors_per_cluster = 0u;
    if (mode == 3u)
        fs.num_fats = 0u;
    if (mode == 4u)
        fs.num_fats = 3u;
    if (mode == 5u)
        fs.sectors_per_fat = 0u;
    if (mode == 6u)
        fs.total_sectors = 1u;
    if (mode == 7u)
        fs.total_sectors = 0xffffffffu;
    if (mode == 8u)
        fs.sectors_per_fat = 1u;
    if (mode == 9u)
        fs.fat_start = 0xffffffffu;
    if (mode == 10u)
        fs.sectors_per_cluster = 3u;
    if (mode == 11u)
        fs.root_dir_entries = 0u;
    return allocate_first() == 0u && reads == 0u && writes == 0u;
}

static uint16_t fixture_cluster(uint32_t index) {
    return (uint16_t)(2u + (index * 73u & 8191u));
}

static int seek_byte(fat16_file_t *file, uint32_t index) {
    unsigned char byte;
    uint16_t cluster = fixture_cluster(index);
    uint32_t offset = index * 4096u + 511u;
    file->position = offset;
    return fat16_read(file, &byte, 1u) == 1 && file->position == offset + 1u &&
           byte == (unsigned char)((cluster >> 8u) + cluster + 511u);
}

static int file_reader_case(char mode) {
    fat16_file_t file = {0};
    uint32_t before;
    unsigned char byte;
    file_read_case = 1;
    fs.data_start = fs.fat_start + (uint32_t)fs.num_fats * fs.sectors_per_fat + 32u;
    for (uint32_t i = 0u; i < 8191u; i++)
        tables[0][fixture_cluster(i)] = fixture_cluster(i + 1u);
    tables[0][fixture_cluster(8191u)] = FAT16_EOC_MAX;
    file.first_cluster = 2u;
    file.file_size = 8192u * 4096u;
    file.is_open = 1;
    if (mode == 's') {
        if (!seek_byte(&file, 8191u)) return 0;
        before = reads;
        return seek_byte(&file, 4875u) && reads - before < 256u &&
               seek_byte(&file, 2478u) && reads - before < 512u &&
               seek_byte(&file, 7812u) && reads - before < 768u;
    }
    if (mode == 't') {
        file.position = 4096u;
        failed_read = reads + 1u;
        if (fat16_read(&file, &byte, 1u) != -1 || file.position != 4096u) return 0;
        failed_read = 0u;
        tables[0][2] = FAT16_EOC_MAX;
        if (fat16_read(&file, &byte, 1u) != 0 || file.position != 4096u) return 0;
        tables[0][2] = fixture_cluster(1u);
        return seek_byte(&file, 1u) && outside_reads == 0u;
    }
    fat16_file_t other = {0};
    other.is_open = 1;
    other.first_cluster = fixture_cluster(1u);
    other.file_size = file.file_size - 4096u;
    if (!seek_byte(&file, 8191u) || fat16_close(&file) != 0 || fat16_read(&file, &byte, 1u) != -1)
        return 0;
    other.position = 1024u * 4096u;
    uint16_t cluster = fixture_cluster(1025u);
    return fat16_read(&other, &byte, 1u) == 1 && byte == (unsigned char)((cluster >> 8u) + cluster);
}

int main(int argc, char **argv) {
    uint32_t mode, i, copy, hash = 2166136261u;
    int ok = 0;
    if (argc != 2 || argv[1][0] < 'a' || argv[1][0] > 'u' || argv[1][1] != 0)
        return 1;
    mode = (uint32_t)(argv[1][0] - 'a');
    prepare(7049u, 15000u);
    if (argv[1][0] >= 's')
        return file_reader_case(argv[1][0]) ? 0 : 2;
    if (mode == 0u) {
        ok = 1;
        for (i = 0u; i < 317u; i++)
            if (!allocated((uint16_t)(7049u + i)))
                ok = 0;
        ok = ok && reads <= 12000u && writes == 634u;
    } else if (mode == 1u) {
        tables[0][42] = tables[1][42] = tables[0][79] = tables[1][79] = FAT16_FREE;
        ok = allocated(42u) && allocated(79u);
    } else if (mode == 2u) {
        prepare(0u, 15000u);
        ok = allocated(2u);
        ok = ok && tables[0][0] == FAT16_FREE && tables[0][1] == FAT16_FREE;
    } else if (mode == 3u) {
        tables[0][255] = tables[1][255] = tables[0][256] = tables[1][256] = FAT16_FREE;
        ok = allocated(255u) && allocated(256u);
    } else if (mode == 4u) {
        prepare(153u, 152u);
        ok = allocated(153u) && allocate_first() == 0u;
    } else if (mode == 5u) {
        prepare(15002u, 15000u);
        ok = allocate_first() == 0u && writes == 0u && outside_reads == 0u;
    } else if (mode == 6u) {
        failed_read = 10u;
        ok = allocate_first() == 0u && writes == 0u;
    } else if (mode == 7u) {
        prepare(2u, 15000u);
        failed_read = 2u;
        ok = allocate_first() == 0u && writes == 0u && tables[0][2] == FAT16_FREE;
    } else if (mode == 8u) {
        prepare(2u, 15000u);
        failed_write = 1u;
        ok =
            allocate_first() == 0u && tables[0][2] == FAT16_FREE && tables[1][2] == FAT16_FREE;
    } else if (mode == 9u) {
        prepare(2u, 15000u);
        failed_write = 2u;
        ok = allocate_first() == 0u && tables[0][2] == FAT16_EOC_MAX &&
             tables[1][2] == FAT16_FREE;
    } else if (mode == 10u) {
        ok = 1;
        for (i = 0u; i < 12u; i++)
            if (!rejected_geometry(i))
                ok = 0;
    } else if (mode == 11u) {
        tables[0][42] = tables[1][42] = FAT16_BAD_CLUSTER;
        tables[0][79] = tables[1][79] = FAT16_EOC_MIN;
        ok = allocated(7049u) && tables[0][42] == FAT16_BAD_CLUSTER &&
             tables[0][79] == FAT16_EOC_MIN;
    } else if (mode == 12u) {
        tables[0][257] = tables[1][257] = FAT16_FREE;
        ok = allocated(257u);
        tables[0][42] = tables[1][42] = FAT16_FREE;
        ok = ok && allocated(42u);
    } else if (mode == 13u) {
        prepare(0xffefu, 65524u);
        ok = allocated(0xffefu) && reads <= 260u && writes == 2u;
        for (i = 0xfff0u; i < 65536u; i++)
            if (tables[0][i] != FAT16_FREE || tables[1][i] != FAT16_FREE)
                ok = 0;
    } else if (mode == 14u) {
        prepare(0xfff0u, 65524u);
        ok = allocate_first() == 0u && writes == 0u && outside_reads == 0u;
        for (i = 0xfff0u; i < 65536u; i++)
            if (tables[0][i] != FAT16_FREE || tables[1][i] != FAT16_FREE)
                ok = 0;
    } else if (mode == 15u) {
        uint32_t cursor = 2u;
        ok = 1;
        for (i = 0u; i < 2651u; i++)
            if (!allocated_from((uint16_t)(7049u + i), &cursor))
                ok = 0;
        ok = ok && reads <= 8100u && writes == 5302u;
    } else if (mode == 16u) {
        uint32_t cursor = 14999u;
        prepare(15002u, 15000u);
        tables[0][42] = tables[1][42] = FAT16_FREE;
        ok = allocated_from(42u, &cursor) && fat16_alloc_cluster(&cursor) == 0u &&
             cursor == 43u && outside_reads == 0u && writes == 2u;
        cursor = 15002u;
        ok = ok && fat16_alloc_cluster(&cursor) == 0u && cursor == 15002u && writes == 2u;
    } else if (mode == 17u) {
        uint32_t cursor = 7049u;
        tables[0][42] = tables[1][42] = FAT16_FREE;
        failed_write = 1u;
        ok = fat16_alloc_cluster(&cursor) == 0u && cursor == 7049u && reads == 2u &&
             writes == 1u && tables[0][42] == FAT16_FREE && tables[1][42] == FAT16_FREE &&
             tables[0][7049] == FAT16_FREE && tables[1][7049] == FAT16_FREE;
    }
    for (copy = 0u; copy < 2u; copy++) {
        const unsigned char *bytes = (const unsigned char *)tables[copy];
        for (i = 0u; i < (uint32_t)fs.sectors_per_fat * 512u; i++)
            hash = (hash ^ bytes[i]) * 16777619u;
    }
    (void)printf("mode=%u reads=%u writes=%u table_fnv=%u outside=%u\n", mode, reads, writes, hash,
                 outside_reads);
    return ok ? 0 : 2;
}
