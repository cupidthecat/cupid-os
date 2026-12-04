/**
 * @file fat16.cc
 * @brief Mount and update the first MBR FAT16 partition using 8.3 names.
 */

#include "fat16.h"
#include "blockcache.h"
#include "debug.h"
#include "fat16_control.h"
#include "kernel.h"
#include "serial.h"
#include "string.h"

static fat16_fs_t fs;
static fat16_file_t open_files[8];
static uint32_t open_file_directory_lba[8];
static uint8_t open_file_directory_index[8];
static int fat16_initialized = 0;
static char fat16_reserved_name83[11];
static int fat16_reservation_active = 0;

/* Output function pointers (can be overridden) */
static void (*fat16_print)(const char *) = print;
static void (*fat16_putchar)(char) = putchar;
static void (*fat16_print_int)(uint32_t) = print_int;

void fat16_set_output(void (*print_fn)(const char *), void (*putchar_fn)(char),
                      void (*print_int_fn)(uint32_t)) {
    if (print_fn)
        fat16_print = print_fn;
    if (putchar_fn)
        fat16_putchar = putchar_fn;
    if (print_int_fn)
        fat16_print_int = print_int_fn;
}

/**
 * fat16_read_fat_entry - Read FAT table entry
 *
 * @param cluster: Cluster number
 * @return FAT entry value
 */
static int fat16_read_fat_entry_checked(uint16_t cluster, uint16_t *out_entry) {
    if (cluster < 2 || !out_entry)
        return -1;

    uint32_t fat_offset = (uint32_t)cluster * 2;
    uint32_t fat_sector = fs.fat_start + (fat_offset / fs.bytes_per_sector);
    uint32_t entry_offset = fat_offset % fs.bytes_per_sector;

    uint8_t buffer[512];
    if (blockcache_read(fat_sector, buffer) != 0) {
        print("FAT16: cannot read FAT\n");
        return -1;
    }

    *out_entry = *(uint16_t *)(&buffer[entry_offset]);
    return 0;
}

static uint16_t fat16_read_fat_entry(uint16_t cluster) {
    uint16_t entry = FAT16_EOC_MAX;
    if (cluster < 2)
        return 0;
    if (fat16_read_fat_entry_checked(cluster, &entry) != 0)
        return FAT16_EOC_MAX;
    return entry;
}

/**
 * fat16_cluster_to_lba - Convert cluster number to LBA
 *
 * @param cluster: Cluster number
 * @return LBA sector address
 */
static uint32_t fat16_cluster_to_lba(uint16_t cluster) {
    if (cluster < 2) {
        return 0;
    }
    return fs.data_start + ((uint32_t)(cluster - 2) * fs.sectors_per_cluster);
}

/**
 * fat16_filename_to_83 - Convert filename to 8.3 format
 *
 * Converts "readme.txt" to "README  TXT"
 *
 * @param input: Input filename
 * @param output: Output buffer (11 bytes)
 */
static void fat16_filename_to_83(const char *input, char *output) {
    int i;

    // Initialize with spaces
    for (i = 0; i < 11; i++) {
        output[i] = ' ';
    }

    // Copy filename part (up to 8 chars before '.')
    i = 0;
    while (*input && *input != '.' && i < 8) {
        if (*input >= 'a' && *input <= 'z') {
            output[i] = (char)(*input - 'a' + 'A');
        } else {
            output[i] = *input;
        }
        input++;
        i++;
    }

    // Skip to extension
    while (*input && *input != '.') {
        input++;
    }
    if (*input == '.') {
        input++;
    }

    // Copy extension (up to 3 chars)
    i = 8;
    while (*input && i < 11) {
        if (*input >= 'a' && *input <= 'z') {
            output[i] = (char)(*input - 'a' + 'A');
        } else {
            output[i] = *input;
        }
        input++;
        i++;
    }
}

static int fat16_name_matches_reservation(const char *filename) {
    char name83[11];
    if (!fat16_reservation_active || !filename)
        return 0;
    for (int i = 0; filename[i]; i++) {
        if (filename[i] == '/')
            return 0;
    }
    fat16_filename_to_83(filename, name83);
    for (int i = 0; i < 11; i++) {
        if (name83[i] != fat16_reserved_name83[i])
            return 0;
    }
    return 1;
}

/**
 * fat16_init - Initialize FAT16 filesystem
 *
 * @return 0 on success, -1 on error
 */
int fat16_init(void) {
    // Read MBR
    uint8_t mbr_buffer[512];
    if (blockcache_read(0, mbr_buffer) != 0) {
        print("FAT16: cannot read MBR\n");
        return -1;
    }

    mbr_t *mbr = (mbr_t *)mbr_buffer;

    // Check signature
    if (mbr->signature != 0xAA55) {
        print("FAT16: invalid MBR signature\n");
        return -1;
    }

    // Find first FAT16 partition
    mbr_partition_t *part = NULL;
    for (int i = 0; i < 4; i++) {
        if (mbr->partitions[i].type == FAT16_TYPE_1 || mbr->partitions[i].type == FAT16_TYPE_2 ||
            mbr->partitions[i].type == FAT16_TYPE_3) {
            part = &mbr->partitions[i];
            break;
        }
    }

    if (!part) {
        print("FAT16: no FAT16 partition found\n");
        return -1;
    }

    fs.partition_lba = part->lba_start;

    // Read boot sector
    uint8_t boot_buffer[512];
    if (blockcache_read(fs.partition_lba, boot_buffer) != 0) {
        print("FAT16: cannot read boot sector\n");
        return -1;
    }

    fat16_boot_sector_t *boot = (fat16_boot_sector_t *)boot_buffer;

    // Parse boot sector
    fs.bytes_per_sector = boot->bytes_per_sector;
    fs.sectors_per_cluster = boot->sectors_per_cluster;
    fs.reserved_sectors = boot->reserved_sectors;
    fs.num_fats = boot->num_fats;
    fs.root_dir_entries = boot->root_dir_entries;
    fs.sectors_per_fat = boot->sectors_per_fat;
    fs.total_sectors =
        boot->total_sectors_16 ? (uint32_t)boot->total_sectors_16 : boot->total_sectors_32;

    /* Validate BPB against our hard-coded assumptions. Many scanners use
     * fixed 512-byte sector buffers and loop `i < 16` dir entries per
     * sector; non-conforming values would cause div-by-zero or OOB reads
     * from a corrupt or hostile disk image.*/
    if (fs.bytes_per_sector != 512u) {
        print("FAT16: unsupported bytes_per_sector (only 512 handled)\n");
        return -1;
    }
    if (fs.sectors_per_cluster == 0u ||
        (fs.sectors_per_cluster & (fs.sectors_per_cluster - 1u)) != 0u) {
        print("FAT16: invalid sectors_per_cluster (must be power of 2)\n");
        return -1;
    }
    if (fs.num_fats == 0u || fs.num_fats > 2u) {
        print("FAT16: invalid num_fats\n");
        return -1;
    }
    if (fs.sectors_per_fat == 0u) {
        print("FAT16: invalid sectors_per_fat\n");
        return -1;
    }
    /* root_dir_entries is uint16 in BPB, max 65535 -> (*32) never wraps 32-bit.
     * Just reject zero so root-dir scans have something to walk.*/
    if (fs.root_dir_entries == 0u) {
        print("FAT16: invalid root_dir_entries\n");
        return -1;
    }
    if (fs.total_sectors == 0u) {
        print("FAT16: invalid total_sectors\n");
        return -1;
    }

    // Calculate layout
    fs.fat_start = fs.partition_lba + fs.reserved_sectors;
    fs.root_dir_start = fs.fat_start + ((uint32_t)fs.num_fats * fs.sectors_per_fat);
    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    fs.data_start = fs.root_dir_start + root_dir_sectors;

    // Initialize open files
    for (int i = 0; i < 8; i++) {
        open_files[i].is_open = 0;
        open_file_directory_lba[i] = 0;
        open_file_directory_index[i] = 0;
    }
    fat16_reservation_active = 0;

    fat16_initialized = 1;

    print("FAT16 filesystem initialized\n");
    debug_print_int("  Partition LBA: ", fs.partition_lba);
    debug_print_int("  FAT start: ", fs.fat_start);
    debug_print_int("  Root dir start: ", fs.root_dir_start);
    debug_print_int("  Data start: ", fs.data_start);
    debug_print_int("  Sectors/cluster: ", fs.sectors_per_cluster);

    return 0;
}

int fat16_is_initialized(void) {
    return fat16_initialized;
}

uint32_t fat16_total_bytes(void) {
    if (!fat16_initialized) {
        return 0;
    }

    return fs.total_sectors * fs.bytes_per_sector;
}

uint32_t fat16_free_bytes(void) {
    uint32_t root_dir_sectors;
    uint32_t data_sectors;
    uint32_t cluster_count;
    uint32_t free_clusters = 0;
    uint32_t cluster_bytes;
    uint32_t c;

    if (!fat16_initialized) {
        return 0;
    }

    root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32u + fs.bytes_per_sector - 1u) / fs.bytes_per_sector;

    data_sectors = fs.total_sectors -
                   ((uint32_t)fs.reserved_sectors +
                    ((uint32_t)fs.num_fats * (uint32_t)fs.sectors_per_fat) + root_dir_sectors);

    cluster_count = data_sectors / (uint32_t)fs.sectors_per_cluster;
    cluster_bytes = (uint32_t)fs.sectors_per_cluster * fs.bytes_per_sector;

    for (c = 2u; c < cluster_count + 2u; c++) {
        if (fat16_read_fat_entry((uint16_t)c) == FAT16_FREE) {
            free_clusters++;
        }
    }

    return free_clusters * cluster_bytes;
}

/* Split "dir/file" into dir_out and name_out.
 * Returns 1 if a slash was found, 0 if flat name.
 * Handles only one level of subdirectory.*/
static int fat16_split_path(const char *path, char *dir_out, char *name_out) {
    int slash = -1;
    int i;
    for (i = 0; path[i]; i++) {
        if (path[i] == '/')
            slash = i;
    }
    if (slash < 0) {
        dir_out[0] = '\0';
        for (i = 0; path[i] && i < 63; i++)
            name_out[i] = path[i];
        name_out[i] = '\0';
        return 0;
    }
    for (i = 0; i < slash && i < 63; i++)
        dir_out[i] = path[i];
    dir_out[i] = '\0';
    int j = 0;
    for (i = slash + 1; path[i] && j < 63; i++, j++)
        name_out[j] = path[i];
    name_out[j] = '\0';
    return 1;
}

/* Resolve a root-directory child without conflating absence and read failure. */
static int fat16_get_dir_cluster_checked(const char *dirname, uint16_t *out_cluster) {
    if (!dirname || !out_cluster)
        return FAT16_OPEN_INVALID;
    *out_cluster = 0;
    char name83[11];
    fat16_filename_to_83(dirname, name83);
    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buf[512];
        if (blockcache_read(fs.root_dir_start + sector, buf) != 0)
            return FAT16_OPEN_IO_ERROR;
        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buf;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00)
                return FAT16_OPEN_NOT_FOUND;
            if ((unsigned char)entries[i].filename[0] == 0xE5)
                continue;
            if (!(entries[i].attributes & FAT_ATTR_DIRECTORY))
                continue;
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;
            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }
            if (match) {
                *out_cluster = entries[i].first_cluster;
                return FAT16_OPEN_OK;
            }
        }
    }
    return FAT16_OPEN_NOT_FOUND;
}

static uint16_t fat16_get_dir_cluster(const char *dirname) {
    uint16_t cluster = 0;
    if (fat16_get_dir_cluster_checked(dirname, &cluster) != FAT16_OPEN_OK)
        return 0;
    return cluster;
}

/* Return 1 if directory cluster contains no entries other than '.'/'..'. */
static int fat16_dir_cluster_is_empty(uint16_t dir_cluster) {
    uint16_t cur = dir_cluster;
    while (cur >= 2 && cur < FAT16_EOC_MIN) {
        uint32_t lba = fat16_cluster_to_lba(cur);
        for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster; s++) {
            uint8_t buf[512];
            if (blockcache_read(lba + s, buf) != 0)
                return 0;
            fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buf;
            for (int i = 0; i < 16; i++) {
                if (entries[i].filename[0] == 0x00)
                    return 1;
                if ((unsigned char)entries[i].filename[0] == 0xE5)
                    continue;
                if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                    continue;

                if (entries[i].filename[0] == '.') {
                    if (entries[i].filename[1] == ' ')
                        continue; /* . */
                    if (entries[i].filename[1] == '.' && entries[i].filename[2] == ' ')
                        continue; /* .. */
                }

                return 0;
            }
        }
        uint16_t next = FAT16_EOC_MAX;
        if (fat16_read_fat_entry_checked(cur, &next) != 0)
            return 0;
        cur = next;
    }
    return 1;
}

/**
 * fat16_open_checked - Open a file and distinguish absence from exhaustion
 *
 * @param filename: Filename to open
 * @return FAT16_OPEN_OK or a distinguished FAT16_OPEN_* error
 */
int fat16_open_checked(const char *filename, fat16_file_t **out_file) {
    if (!filename || !filename[0] || !out_file) {
        return FAT16_OPEN_INVALID;
    }
    *out_file = NULL;
    if (!fat16_initialized) {
        print("No FAT16 filesystem mounted\n");
        return FAT16_OPEN_IO_ERROR;
    }
    {
        int free_handle = 0;
        for (int i = 0; i < 8; i++) {
            if (!open_files[i].is_open) {
                free_handle = 1;
                break;
            }
        }
        if (!free_handle)
            return FAT16_OPEN_NO_HANDLES;
    }

    /* Handle subdirectory path (e.g., "asm/hello.txt") */
    {
        char dir_part[64], name_part[64];
        if (fat16_split_path(filename, dir_part, name_part) && dir_part[0]) {
            uint16_t dir_cluster = 0;
            int dir_status = fat16_get_dir_cluster_checked(dir_part, &dir_cluster);
            if (dir_status != FAT16_OPEN_OK)
                return dir_status;
            char name83s[11];
            fat16_filename_to_83(name_part, name83s);
            uint16_t cur = dir_cluster;
            while (cur >= 2 && cur < FAT16_EOC_MIN) {
                uint32_t lba = fat16_cluster_to_lba(cur);
                for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster; s++) {
                    uint8_t buf[512];
                    if (blockcache_read(lba + s, buf) != 0)
                        return FAT16_OPEN_IO_ERROR;
                    fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buf;
                    for (int i = 0; i < 16; i++) {
                        if (entries[i].filename[0] == 0x00)
                            return FAT16_OPEN_NOT_FOUND;
                        if ((unsigned char)entries[i].filename[0] == 0xE5)
                            continue;
                        if (entries[i].attributes & (FAT_ATTR_VOLUME_ID | FAT_ATTR_DIRECTORY))
                            continue;
                        int match = 1;
                        for (int j = 0; j < 11; j++) {
                            if (entries[i].filename[j] != name83s[j]) {
                                match = 0;
                                break;
                            }
                        }
                        if (match) {
                            for (int j = 0; j < 8; j++) {
                                if (!open_files[j].is_open) {
                                    open_files[j].first_cluster = entries[i].first_cluster;
                                    open_files[j].file_size = entries[i].file_size;
                                    open_files[j].position = 0;
                                    open_files[j].is_open = 1;
                                    open_file_directory_lba[j] = lba + s;
                                    open_file_directory_index[j] = (uint8_t)i;
                                    open_files[j].cached_cluster = entries[i].first_cluster;
                                    open_files[j].cached_cluster_index = 0;
                                    open_files[j].cache_valid = 1;
                                    open_files[j].read_checkpoint_count = 0;
                                    *out_file = &open_files[j];
                                    return FAT16_OPEN_OK;
                                }
                            }
                            return FAT16_OPEN_NO_HANDLES;
                        }
                    }
                }
                uint16_t next = FAT16_EOC_MAX;
                if (fat16_read_fat_entry_checked(cur, &next) != 0)
                    return FAT16_OPEN_IO_ERROR;
                cur = next;
            }
            return FAT16_OPEN_NOT_FOUND;
        }
    }

    // Convert filename to 8.3 format
    char name83[11];
    fat16_filename_to_83(filename, name83);

    // Search root directory
    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0) {
            return FAT16_OPEN_IO_ERROR;
        }

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00) {
                return FAT16_OPEN_NOT_FOUND;
            }

            if ((unsigned char)entries[i].filename[0] == 0xE5) {
                continue;
            }

            // Skip volume labels and directories
            if (entries[i].attributes & (FAT_ATTR_VOLUME_ID | FAT_ATTR_DIRECTORY)) {
                continue;
            }

            // Compare filename
            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                // Found file - allocate file descriptor
                for (int j = 0; j < 8; j++) {
                    if (!open_files[j].is_open) {
                        open_files[j].first_cluster = entries[i].first_cluster;
                        open_files[j].file_size = entries[i].file_size;
                        open_files[j].position = 0;
                        open_files[j].is_open = 1;
                        open_file_directory_lba[j] = fs.root_dir_start + sector;
                        open_file_directory_index[j] = (uint8_t)i;
                        open_files[j].cached_cluster = entries[i].first_cluster;
                        open_files[j].cached_cluster_index = 0;
                        open_files[j].cache_valid = 1;
                        open_files[j].read_checkpoint_count = 0;
                        *out_file = &open_files[j];
                        return FAT16_OPEN_OK;
                    }
                }
                print("FAT16: too many open files\n");
                return FAT16_OPEN_NO_HANDLES;
            }
        }
    }

    return FAT16_OPEN_NOT_FOUND;
}

fat16_file_t *fat16_open(const char *filename) {
    fat16_file_t *file = NULL;
    if (fat16_open_checked(filename, &file) != FAT16_OPEN_OK) {
        return NULL;
    }
    return file;
}

/* A checkpoint every 256 links covers the FAT16 cluster index space.
 * A handle's open-directory entry protects the chain from replacement. */
#define FAT16_READ_CHECKPOINT_STRIDE 256u

static void fat16_remember_read_cluster(fat16_file_t *file, uint32_t index, uint16_t cluster) {
    uint32_t checkpoint = index / FAT16_READ_CHECKPOINT_STRIDE;
    if (!(index % FAT16_READ_CHECKPOINT_STRIDE) &&
        checkpoint < sizeof(file->read_checkpoints) / sizeof(file->read_checkpoints[0]) &&
        checkpoint == (uint32_t)file->read_checkpoint_count + 1u &&
        cluster >= 2 && cluster < FAT16_EOC_MIN) {
        file->read_checkpoints[checkpoint] = cluster;
        file->read_checkpoint_count = (uint8_t)checkpoint;
    }
}

/**
 * fat16_read - Read from file
 *
 * @param file: File handle
 * @param buffer: Buffer to read into
 * @param count: Number of bytes to read
 * @return Bytes read, or -1 on error
 */
int fat16_read(fat16_file_t *file, void *buffer, uint32_t count) {
    if (!file || !file->is_open || (!buffer && count > 0u)) {
        return -1;
    }

    /* Subtractive clamping cannot wrap when count is UINT32_MAX. */
    if (file->position >= file->file_size) {
        return 0;
    }
    if (count > file->file_size - file->position) {
        count = file->file_size - file->position;
    }

    if (count == 0) {
        return 0;
    }

    uint32_t bytes_read = 0;
    uint32_t cluster_size = (uint32_t)fs.sectors_per_cluster * fs.bytes_per_sector;
    uint32_t target_cluster_index = file->position / cluster_size;
    uint32_t offset_in_cluster = file->position % cluster_size;

    uint16_t current_cluster = file->first_cluster;
    uint32_t current_cluster_index = 0;

    if (file->cache_valid && file->cached_cluster >= 2 &&
        target_cluster_index >= file->cached_cluster_index) {
        current_cluster = file->cached_cluster;
        current_cluster_index = file->cached_cluster_index;
    }
    uint32_t checkpoint = target_cluster_index / FAT16_READ_CHECKPOINT_STRIDE;
    if (checkpoint > file->read_checkpoint_count)
        checkpoint = file->read_checkpoint_count;
    uint32_t checkpoint_index = checkpoint * FAT16_READ_CHECKPOINT_STRIDE;
    if (checkpoint_index > current_cluster_index) {
        current_cluster = file->read_checkpoints[checkpoint];
        current_cluster_index = checkpoint_index;
    }

    while (current_cluster_index < target_cluster_index) {
        uint16_t next_cluster = FAT16_EOC_MAX;
        if (fat16_read_fat_entry_checked(current_cluster, &next_cluster) != 0)
            return -1;
        if (next_cluster >= FAT16_EOC_MIN) {
            return (int)bytes_read;
        }
        current_cluster = next_cluster;
        current_cluster_index++;
        fat16_remember_read_cluster(file, current_cluster_index, current_cluster);
    }

    // Read data
    uint8_t sector_buffer[512];

    while (bytes_read < count) {
        uint32_t cluster_lba = fat16_cluster_to_lba(current_cluster);
        uint32_t sector_in_cluster = offset_in_cluster / fs.bytes_per_sector;
        uint32_t offset_in_sector = offset_in_cluster % fs.bytes_per_sector;

        if (blockcache_read(cluster_lba + sector_in_cluster, sector_buffer) != 0) {
            return -1;
        }

        uint32_t bytes_to_copy = fs.bytes_per_sector - offset_in_sector;
        if (bytes_to_copy > count - bytes_read) {
            bytes_to_copy = count - bytes_read;
        }

        memcpy((uint8_t *)buffer + bytes_read, sector_buffer + offset_in_sector, bytes_to_copy);
        bytes_read += bytes_to_copy;
        offset_in_cluster += bytes_to_copy;

        // Check if we need to move to next cluster
        if (offset_in_cluster >= cluster_size) {
            offset_in_cluster -= cluster_size;
            uint16_t next_cluster = FAT16_EOC_MAX;
            if (fat16_read_fat_entry_checked(current_cluster, &next_cluster) != 0)
                return -1;
            current_cluster = next_cluster;
            current_cluster_index++;
            fat16_remember_read_cluster(file, current_cluster_index, current_cluster);
            if (current_cluster >= FAT16_EOC_MIN) {
                break;
            }
        }
    }

    file->position += bytes_read;
    if (current_cluster >= 2 && current_cluster < FAT16_EOC_MIN) {
        file->cached_cluster = current_cluster;
        file->cached_cluster_index = current_cluster_index;
        file->cache_valid = 1;
    } else {
        file->cache_valid = 0;
    }
    return (int)bytes_read;
}

/**
 * fat16_close - Close file
 *
 * @param file: File handle
 * @return 0 on success
 */
int fat16_close(fat16_file_t *file) {
    if (!file) {
        return -1;
    }
    file->is_open = 0;
    return 0;
}

static int fat16_directory_entry_is_open(uint32_t lba, uint8_t entry_index) {
    for (int i = 0; i < 8; i++) {
        if (open_files[i].is_open && open_file_directory_lba[i] == lba &&
            open_file_directory_index[i] == entry_index) {
            return 1;
        }
    }
    return 0;
}

int fat16_reserve_file(const char *filename) {
    char name83[11];
    if (!fat16_initialized || !filename || !filename[0])
        return -1;
    for (int i = 0; filename[i]; i++) {
        if (filename[i] == '/')
            return -1;
    }
    fat16_filename_to_83(filename, name83);

    if (fat16_reservation_active) {
        for (int i = 0; i < 11; i++) {
            if (name83[i] != fat16_reserved_name83[i])
                return FAT16_BUSY;
        }
        return 0;
    }

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32u + fs.bytes_per_sector - 1u) / fs.bytes_per_sector;
    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint32_t lba = fs.root_dir_start + sector;
        uint8_t buffer[512];
        if (blockcache_read(lba, buffer) != 0)
            return -1;
        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00)
                goto reserve;
            if ((unsigned char)entries[i].filename[0] == 0xE5 ||
                (entries[i].attributes & FAT_ATTR_VOLUME_ID))
                continue;
            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }
            if (!match)
                continue;
            if ((entries[i].attributes & FAT_ATTR_DIRECTORY) ||
                fat16_directory_entry_is_open(lba, (uint8_t)i)) {
                return FAT16_BUSY;
            }
            goto reserve;
        }
    }

reserve:
    for (int i = 0; i < 11; i++)
        fat16_reserved_name83[i] = name83[i];
    fat16_reservation_active = 1;
    return 0;
}

int fat16_release_file_reservation(const char *filename) {
    if (!fat16_name_matches_reservation(filename))
        return -1;
    fat16_reservation_active = 0;
    for (int i = 0; i < 11; i++)
        fat16_reserved_name83[i] = ' ';
    return 0;
}

int fat16_file_is_reserved(const char *filename) {
    return fat16_name_matches_reservation(filename);
}

/* FAT16 Write Support */

/**
 * fat16_write_fat_entry - Write a FAT table entry
 *
 * Writes to all FAT copies to keep them in sync.
 *
 * @param cluster: Cluster number
 * @param value: Value to write
 * @return 0 on success, -1 on error
 */
static int fat16_write_fat_entry(uint16_t cluster, uint16_t value) {
    if (cluster < 2) {
        serial_printf("[fat16_write_fat_entry] ERROR: invalid cluster %u\n", cluster);
        return -1;
    }

    uint32_t fat_offset = (uint32_t)cluster * 2;
    uint32_t sector_offset = fat_offset / fs.bytes_per_sector;
    uint32_t entry_offset = fat_offset % fs.bytes_per_sector;

    /* Write to each FAT copy */
    for (uint8_t fat_num = 0; fat_num < fs.num_fats; fat_num++) {
        uint32_t fat_sector =
            fs.fat_start + ((uint32_t)fat_num * fs.sectors_per_fat) + sector_offset;

        uint8_t buffer[512];
        int read_rc = blockcache_read(fat_sector, buffer);
        if (read_rc != 0) {
            serial_printf("[fat16_write_fat_entry] ERROR: read FAT%u sector %u failed (rc=%d)\n",
                          fat_num, fat_sector, read_rc);
            return -1;
        }

        *(uint16_t *)(&buffer[entry_offset]) = value;

        int write_rc = blockcache_write(fat_sector, buffer);
        if (write_rc != 0) {
            serial_printf("[fat16_write_fat_entry] ERROR: write FAT%u sector %u failed (rc=%d)\n",
                          fat_num, fat_sector, write_rc);
            return -1;
        }
    }
    return 0;
}

/**
 * @brief Reserve a cluster and advance this file's scan cursor.
 *
 * Start at cluster 2 for a new chain. Wrap once to check for earlier free
 * entries if the rest of the FAT is full. Advance only after both FATs
 * accept the end-of-chain marker.
 */
static uint16_t fat16_alloc_cluster(uint32_t *cursor) {
    if (fs.bytes_per_sector != 512u || fs.sectors_per_cluster == 0u ||
        (fs.sectors_per_cluster & (fs.sectors_per_cluster - 1u)) != 0u || fs.num_fats == 0u ||
        fs.num_fats > 2u || fs.sectors_per_fat == 0u || fs.root_dir_entries == 0u ||
        fs.fat_start > 0xffffffffu - (uint32_t)fs.num_fats * fs.sectors_per_fat) {
        return 0;
    }
    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    uint32_t metadata_sectors =
        fs.reserved_sectors + (uint32_t)fs.num_fats * fs.sectors_per_fat + root_dir_sectors;
    if (fs.total_sectors <= metadata_sectors)
        return 0;
    uint32_t data_sectors = fs.total_sectors - metadata_sectors;
    uint32_t total_clusters = data_sectors / fs.sectors_per_cluster;
    if (total_clusters > 65533u || total_clusters + 2u > (uint32_t)fs.sectors_per_fat * (512u / 2u))
        return 0;
    uint32_t limit = total_clusters + 2u;
    if (limit > FAT16_RESERVED_MIN)
        limit = FAT16_RESERVED_MIN;
    uint32_t start = *cursor < limit ? *cursor : 2u;
    uint32_t cluster = start;
    uint32_t end = limit;
    uint8_t buffer[512];

    for (;;) {
        if (cluster >= end) {
            if (end == start || start == 2u)
                break;
            cluster = 2u;
            end = start;
        }
        uint32_t offset = cluster * 2u;
        uint32_t sector = offset / 512u;
        uint32_t position = offset % 512u;
        if (blockcache_read(fs.fat_start + sector, buffer) != 0)
            return 0;
        while (position < 512u && cluster < end) {
            uint16_t entry =
                (uint16_t)((uint16_t)buffer[position] | ((uint16_t)buffer[position + 1u] << 8u));
            if (entry == FAT16_FREE) {
                if (fat16_write_fat_entry((uint16_t)cluster, FAT16_EOC_MAX) != 0)
                    return 0;
                *cursor = cluster + 1u;
                return (uint16_t)cluster;
            }
            cluster++;
            position += 2u;
        }
    }
    serial_printf("[fat16_alloc_cluster] DISK FULL: no free clusters (total=%u)\n", total_clusters);
    return 0; /* No free clusters */
}

/**
 * fat16_free_chain - Free a cluster chain starting at the given cluster
 *
 * Follows the FAT chain and marks each cluster as free.
 *
 * @param cluster: Starting cluster of chain
 */
static void fat16_free_chain(uint16_t cluster) {
    while (cluster >= 2 && cluster < FAT16_EOC_MIN && cluster != FAT16_BAD_CLUSTER) {
        uint16_t next = fat16_read_fat_entry(cluster);
        fat16_write_fat_entry(cluster, FAT16_FREE);
        cluster = next;
    }
}

static void fat16_release_unpublished_chain(uint16_t cluster) {
    if (cluster >= 2) {
        fat16_free_chain(cluster);
        if (blockcache_sync() != 0) {
            serial_printf("[fat16_write_file] unpublished chain cleanup did not sync\n");
        }
    }
}

static void fat16_release_unpublished_pair(uint16_t chain, uint16_t detached) {
    if (detached >= 2)
        fat16_free_chain(detached);
    if (chain >= 2)
        fat16_free_chain(chain);
    if ((detached >= 2 || chain >= 2) && blockcache_sync() != 0) {
        serial_printf("[fat16_write_file] detached chain cleanup did not sync\n");
    }
}

static int fat16_publish_directory_sector(uint32_t lba, const uint8_t *updated,
                                          const uint8_t *original, uint16_t new_chain) {
    if (blockcache_write(lba, updated) != 0) {
        fat16_release_unpublished_chain(new_chain);
        return -1;
    }
    if (blockcache_sync() == 0) {
        return 0;
    }

    serial_printf("[fat16_write_file] directory commit failed at LBA %u; rolling back\n", lba);
    if (blockcache_write(lba, original) == 0 && blockcache_sync() == 0) {
        fat16_release_unpublished_chain(new_chain);
    } else {
        serial_printf(
            "[fat16_write_file] directory rollback failed at LBA %u; preserving both chains\n",
            lba);
    }
    return -1;
}

static int fat16_publish_deleted_sector(uint32_t lba, const uint8_t *updated,
                                        const uint8_t *original) {
    if (blockcache_write(lba, updated) != 0) {
        return -1;
    }
    if (blockcache_sync() == 0) {
        return 0;
    }

    serial_printf("[fat16_delete_file] directory commit failed at LBA %u; rolling back\n", lba);
    if (blockcache_write(lba, original) != 0 || blockcache_sync() != 0) {
        serial_printf("[fat16_delete_file] directory rollback failed at LBA %u; retaining the "
                      "cluster chain\n",
                      lba);
    }
    return -1;
}

/**
 * fat16_write_file - Write (create or overwrite) a file in the root directory
 *
 * If the file already exists, its old cluster chain is freed and replaced.
 * If it doesn't exist, a new directory entry is created.
 *
 * @param filename: 8.3 filename (e.g. "README.TXT")
 * @param data: File content buffer
 * @param size: Number of bytes to write
 * @return Bytes written on success, -1 on error
 */
static int fat16_write_source(const char *filename, const void *data, uint32_t size,
                              fat16_read_source_t read_source, void *context);

int fat16_write_file(const char *filename, const void *data, uint32_t size) {
    return fat16_write_source(filename, data, size, NULL, NULL);
}

static int fat16_write_source(const char *filename, const void *data, uint32_t size,
                              fat16_read_source_t read_source, void *context) {
    serial_printf("[fat16_write_file] START: filename='%s' size=%u\n",
                  filename ? filename : "(null)", size);

    if (!fat16_initialized) {
        serial_printf("[fat16_write_file] ERROR: not initialized\n");
        print("No FAT16 filesystem mounted\n");
        return -1;
    }
    if (!filename || (!data && !read_source && size > 0)) {
        serial_printf("[fat16_write_file] ERROR: invalid input\n");
        return -1;
    }
    if (!read_source && fat16_name_matches_reservation(filename)) {
        return FAT16_BUSY;
    }

    /* Convert filename to 8.3 format */
    char name83[11];
    fat16_filename_to_83(filename, name83);
    serial_printf("[fat16_write_file] name83='%c%c%c%c%c%c%c%c.%c%c%c'\n", name83[0], name83[1],
                  name83[2], name83[3], name83[4], name83[5], name83[6], name83[7], name83[8],
                  name83[9], name83[10]);

    /* Allocate cluster chain for the new data */
    uint32_t cluster_size = (uint32_t)fs.sectors_per_cluster * fs.bytes_per_sector;
    uint32_t clusters_needed = 0;
    if (cluster_size == 0)
        return -1;
    if (size > 0) {
        clusters_needed = size / cluster_size;
        if (size % cluster_size != 0)
            clusters_needed++;
    }

    serial_printf("[fat16_write_file] size=%u cluster_size=%u clusters_needed=%u\n", size,
                  cluster_size, clusters_needed);

    uint16_t first_cluster = 0;
    uint16_t prev_cluster = 0;
    uint32_t allocation_cursor = 2u;

    for (uint32_t i = 0; i < clusters_needed; i++) {
        uint16_t c = fat16_alloc_cluster(&allocation_cursor);
        if (c == 0) {
            fat16_release_unpublished_chain(first_cluster);
            serial_printf("[fat16_write_file] alloc failed at cluster %u/%u\n", i, clusters_needed);
            print("FAT16: disk full\n");
            return -1;
        }
        if (i == 0) {
            first_cluster = c;
            serial_printf("[ALLOC] cluster[0]=%u (first)\n", c);
        } else {
            /* Link previous cluster to this one */
            if (i < 5 || i % 50 == 0 || i >= clusters_needed - 5) {
                serial_printf("[ALLOC] cluster[%u]=%u, linking [%u]=%u -> %u\n", i, c, i - 1,
                              prev_cluster, c);
            }
            int link_rc = fat16_write_fat_entry(prev_cluster, c);
            if (link_rc != 0) {
                serial_printf("[ALLOC] ERROR: link failed at cluster[%u]: FAT[%u]=%u returned %d\n",
                              i, prev_cluster, c, link_rc);
                fat16_release_unpublished_pair(first_cluster, c);
                return -1;
            }
        }
        prev_cluster = c;
    }

    /* Mark the last cluster with EOC marker */
    if (clusters_needed > 0) {
        serial_printf("[ALLOC] Setting EOC: FAT[%u]=%u (cluster[%u])\n", prev_cluster,
                      FAT16_EOC_MAX, clusters_needed - 1);
        int eoc_rc = fat16_write_fat_entry(prev_cluster, FAT16_EOC_MAX);
        if (eoc_rc != 0) {
            serial_printf("[ALLOC] ERROR: EOC write failed! FAT[%u]=0x%04X returned %d\n",
                          prev_cluster, FAT16_EOC_MAX, eoc_rc);
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }
        serial_printf("[ALLOC] EOC marker set successfully\n");
    }

    /* Flush FAT writes to ensure chain is on disk */
    if (blockcache_sync() != 0) {
        serial_printf("[fat16_write_file] FAT chain sync failed\n");
        fat16_release_unpublished_chain(first_cluster);
        return -1;
    }

    /* Verify FAT chain integrity */
    {
        serial_printf("[fat16_write_file] Verifying FAT chain: first=%u\n", first_cluster);
        uint16_t verify_cluster = first_cluster;
        uint32_t chain_len = 0;
        while (verify_cluster >= 2 && verify_cluster < FAT16_EOC_MIN &&
               chain_len < clusters_needed + 10) {
            uint16_t next = fat16_read_fat_entry(verify_cluster);
            if (chain_len < 5 || chain_len % 50 == 0) {
                serial_printf("[VERIFY] chain[%u] = %u -> %u (EOC if >= 0x%04X)\n", chain_len,
                              verify_cluster, next, FAT16_EOC_MIN);
            }
            verify_cluster = next;
            chain_len++;
        }
        serial_printf("[VERIFY] Chain length: %u (expected %u)\n", chain_len, clusters_needed);
        if (chain_len != clusters_needed) {
            serial_printf("[VERIFY] ERROR: Chain length mismatch!\n");
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }
    }

    /* Write file data to the allocated clusters */
    {
        uint16_t cur_cluster = first_cluster;
        uint32_t bytes_written = 0;
        uint32_t clusters_written = 0;

        /* Write to ALL allocated clusters (determined by clusters_needed) */
        while (clusters_written < clusters_needed && cur_cluster >= 2 &&
               cur_cluster < FAT16_EOC_MIN) {
            uint32_t cluster_lba = fat16_cluster_to_lba(cur_cluster);

            /* Log first few and some later clusters */
            if (clusters_written < 5 || clusters_written % 50 == 0) {
                serial_printf("[WRITE] cluster[%u]=%u -> LBA %u-%u\n", clusters_written,
                              cur_cluster, cluster_lba, cluster_lba + fs.sectors_per_cluster - 1);
            }

            /* Write ALL sectors in this cluster, even if past EOF */
            for (uint8_t s = 0; s < fs.sectors_per_cluster; s++) {
                uint8_t sector_buf[512];
                memset(sector_buf, 0, 512);

                /* Only copy data if we haven't written everything yet */
                if (bytes_written < size) {
                    uint32_t to_copy = size - bytes_written;
                    if (to_copy > fs.bytes_per_sector)
                        to_copy = fs.bytes_per_sector;

                    if (read_source) {
                        if (read_source(context, sector_buf, to_copy) != (int)to_copy) {
                            fat16_release_unpublished_chain(first_cluster);
                            return -1;
                        }
                    } else {
                        memcpy(sector_buf, (const uint8_t *)data + bytes_written, to_copy);
                    }
                    bytes_written += to_copy;
                }
                /* If bytes_written >= size, sector_buf remains all zeros */

                if (blockcache_write(cluster_lba + (uint32_t)s, sector_buf) != 0) {
                    print("FAT16: write failed\n");
                    fat16_release_unpublished_chain(first_cluster);
                    return -1;
                }
            }

            clusters_written++;

            uint16_t next_cluster = fat16_read_fat_entry(cur_cluster);
            if (clusters_written < 5 || clusters_written % 50 == 0) {
                serial_printf("[WRITE] cluster %u -> next %u (EOC if >= 0x%04X)\n", cur_cluster,
                              next_cluster, FAT16_EOC_MIN);
            }
            cur_cluster = next_cluster;
        }

        /* Verify all data was written */
        serial_printf("[fat16_write_file] wrote %u clusters, %u bytes (size=%u)\n",
                      clusters_written, bytes_written, size);
        if (bytes_written < size) {
            print("FAT16: write incomplete - wrote ");
            debug_print_int("", bytes_written);
            print(" of ");
            debug_print_int("", size);
            print(" bytes\n");
            serial_printf("[fat16_write_file] INCOMPLETE: %u < %u\n", bytes_written, size);
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }

        /* Finish data writeback before publishing the new directory entry. */
        serial_printf("[WRITE] Final flush after writing all %u clusters\n", clusters_written);
        if (blockcache_sync() != 0) {
            serial_printf("[fat16_write_file] final data sync failed\n");
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }
    }

    /* Find or create directory entry */

    /* Handle subdirectory path (e.g. "asm/hello.txt") */
    {
        char dir_part[64], name_part[64];
        if (fat16_split_path(filename, dir_part, name_part) && dir_part[0]) {
            uint16_t dir_cluster = fat16_get_dir_cluster(dir_part);
            if (!dir_cluster) {
                fat16_release_unpublished_chain(first_cluster);
                return -1;
            }
            /* Rebuild 8.3 name from just the base filename */
            fat16_filename_to_83(name_part, name83);
            int sub_found = 0;
            uint16_t old_cluster = 0;
            uint16_t cur = dir_cluster;
            while (cur >= 2 && cur < FAT16_EOC_MIN && !sub_found) {
                uint32_t lba = fat16_cluster_to_lba(cur);
                for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster && !sub_found; s++) {
                    uint8_t buffer[512];
                    if (blockcache_read(lba + s, buffer) != 0) {
                        fat16_release_unpublished_chain(first_cluster);
                        return -1;
                    }
                    uint8_t original[512];
                    memcpy(original, buffer, sizeof(original));
                    fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
                    for (int i = 0; i < 16; i++) {
                        if (entries[i].filename[0] == 0x00) {
                            /* Create new entry here */
                            memset(&entries[i], 0, sizeof(fat16_dir_entry_t));
                            for (int j = 0; j < 8; j++)
                                entries[i].filename[j] = name83[j];
                            for (int j = 0; j < 3; j++)
                                entries[i].ext[j] = name83[8 + j];
                            entries[i].attributes = FAT_ATTR_ARCHIVE;
                            entries[i].first_cluster = first_cluster;
                            entries[i].file_size = size;
                            if (i + 1 < 16)
                                entries[i + 1].filename[0] = 0x00;
                            if (fat16_publish_directory_sector(lba + s, buffer, original,
                                                               first_cluster) < 0)
                                return -1;
                            sub_found = 1;
                            break;
                        }
                        if ((unsigned char)entries[i].filename[0] == 0xE5)
                            continue;
                        if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                            continue;
                        int match = 1;
                        for (int j = 0; j < 11; j++) {
                            if (entries[i].filename[j] != name83[j]) {
                                match = 0;
                                break;
                            }
                        }
                        if (match) {
                            if (entries[i].attributes & FAT_ATTR_DIRECTORY) {
                                fat16_release_unpublished_chain(first_cluster);
                                return -1;
                            }
                            if (fat16_directory_entry_is_open(lba + s, (uint8_t)i)) {
                                fat16_release_unpublished_chain(first_cluster);
                                return FAT16_BUSY;
                            }
                            old_cluster = entries[i].first_cluster;
                            entries[i].first_cluster = first_cluster;
                            entries[i].file_size = size;
                            entries[i].attributes = FAT_ATTR_ARCHIVE;
                            if (fat16_publish_directory_sector(lba + s, buffer, original,
                                                               first_cluster) < 0)
                                return -1;
                            sub_found = 1;
                            break;
                        }
                    }
                }
                cur = fat16_read_fat_entry(cur);
            }
            if (!sub_found) {
                fat16_release_unpublished_chain(first_cluster);
                return -1;
            }
            if (old_cluster >= 2) {
                fat16_free_chain(old_cluster);
                if (blockcache_sync() != 0) {
                    serial_printf(
                        "[fat16_write_file] old subdirectory chain cleanup did not sync\n");
                }
            }
            return (int)size;
        }
    }

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;

    serial_printf("[fat16_write_file] searching directory: root_dir_start=%u sectors=%u\n",
                  fs.root_dir_start, root_dir_sectors);

    int found = 0;
    int free_entry_sector = -1;
    int free_entry_index = -1;
    uint16_t old_cluster = 0;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0) {
            serial_printf("[fat16_write_file] ERROR: blockcache_read failed at sector %u\n",
                          fs.root_dir_start + sector);
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }
        uint8_t original[512];
        memcpy(original, buffer, sizeof(original));

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            /* End of directory? */
            if (entries[i].filename[0] == 0x00) {
                if (free_entry_sector < 0) {
                    free_entry_sector = (int)sector;
                    free_entry_index = i;
                }
                goto dir_search_done;
            }

            /* Deleted entry - remember as free slot */
            if ((unsigned char)entries[i].filename[0] == 0xE5) {
                if (free_entry_sector < 0) {
                    free_entry_sector = (int)sector;
                    free_entry_index = i;
                }
                continue;
            }

            /* Volume labels do not share the ordinary file namespace. */
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;

            /* Compare filename */
            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                if (entries[i].attributes & FAT_ATTR_DIRECTORY) {
                    fat16_release_unpublished_chain(first_cluster);
                    return -1;
                }
                if (fat16_directory_entry_is_open(fs.root_dir_start + sector, (uint8_t)i)) {
                    fat16_release_unpublished_chain(first_cluster);
                    return FAT16_BUSY;
                }
                old_cluster = entries[i].first_cluster;
                entries[i].first_cluster = first_cluster;
                entries[i].file_size = size;
                entries[i].attributes = FAT_ATTR_ARCHIVE;

                if (fat16_publish_directory_sector(fs.root_dir_start + sector, buffer, original,
                                                   first_cluster) < 0)
                    return -1;

                found = 1;
                break;
            }
        }
        if (found)
            break;
    }

dir_search_done:
    serial_printf("[fat16_write_file] dir search done: found=%d free_sector=%d free_index=%d\n",
                  found, free_entry_sector, free_entry_index);

    if (!found) {
        /* Create new directory entry */
        if (free_entry_sector < 0) {
            serial_printf("[fat16_write_file] ERROR: root directory full\n");
            print("FAT16: root directory full\n");
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }

        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + (uint32_t)free_entry_sector, buffer) != 0) {
            fat16_release_unpublished_chain(first_cluster);
            return -1;
        }
        uint8_t original[512];
        memcpy(original, buffer, sizeof(original));

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        fat16_dir_entry_t *entry = &entries[free_entry_index];
        int was_end_marker = entry->filename[0] == 0x00;

        /* Zero out the entry */
        memset(entry, 0, sizeof(fat16_dir_entry_t));

        /* Set filename */
        for (int j = 0; j < 8; j++)
            entry->filename[j] = name83[j];
        for (int j = 0; j < 3; j++)
            entry->ext[j] = name83[8 + j];

        entry->attributes = FAT_ATTR_ARCHIVE;
        entry->first_cluster = first_cluster;
        entry->file_size = size;

        /* If this was the end-of-directory marker, write a new end marker
         * in the next slot (if within same sector)*/
        if (was_end_marker) {
            /* Was a 0x00 entry, need to put a new 0x00 terminator after */
            if (free_entry_index + 1 < 16) {
                if (entries[free_entry_index + 1].filename[0] != 0x00 &&
                    (unsigned char)entries[free_entry_index + 1].filename[0] != 0xE5) {
                    /* There's already data after, no need for terminator */
                } else {
                    entries[free_entry_index + 1].filename[0] = 0x00;
                }
            }
        }

        /* Write the entry back (it was zeroed above, set filename now) */
        for (int j = 0; j < 8; j++)
            entry->filename[j] = name83[j];
        for (int j = 0; j < 3; j++)
            entry->ext[j] = name83[8 + j];
        entry->attributes = FAT_ATTR_ARCHIVE;
        entry->first_cluster = first_cluster;
        entry->file_size = size;

        if (fat16_publish_directory_sector(fs.root_dir_start + (uint32_t)free_entry_sector, buffer,
                                           original, first_cluster) < 0)
            return -1;
    }

    /* The replacement entry is durable before its old allocation is released. */
    if (old_cluster >= 2) {
        fat16_free_chain(old_cluster);
        if (blockcache_sync() != 0) {
            serial_printf("[fat16_write_file] old root chain cleanup did not sync\n");
        }
    }

    return (int)size;
}

int fat16_write_reserved_file(const char *filename, uint32_t size,
                              fat16_read_source_t read_source, void *context) {
    if (!read_source)
        return -1;
    return fat16_write_source(filename, NULL, size, read_source, context);
}

/**
 * fat16_delete_file - Delete a file from the root directory
 *
 * Marks the directory entry as deleted (0xE5) and frees the cluster chain.
 *
 * @param filename: 8.3 filename to delete
 * @return 0 on success, -1 on error
 */
int fat16_delete_file(const char *filename) {
    if (!fat16_initialized)
        return -1;
    if (fat16_name_matches_reservation(filename))
        return FAT16_BUSY;

    /* Handle subdirectory path */
    {
        char dir_part[64], name_part[64];
        if (fat16_split_path(filename, dir_part, name_part) && dir_part[0]) {
            uint16_t dir_cluster = fat16_get_dir_cluster(dir_part);
            if (!dir_cluster)
                return -1;
            char name83s[11];
            fat16_filename_to_83(name_part, name83s);
            uint16_t cur = dir_cluster;
            while (cur >= 2 && cur < FAT16_EOC_MIN) {
                uint32_t lba = fat16_cluster_to_lba(cur);
                for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster; s++) {
                    uint8_t buffer[512];
                    if (blockcache_read(lba + s, buffer) != 0)
                        return -1;
                    uint8_t original[512];
                    memcpy(original, buffer, sizeof(original));
                    fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
                    for (int i = 0; i < 16; i++) {
                        if (entries[i].filename[0] == 0x00)
                            return -1;
                        if ((unsigned char)entries[i].filename[0] == 0xE5)
                            continue;
                        if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                            continue;
                        int match = 1;
                        for (int j = 0; j < 11; j++) {
                            if (entries[i].filename[j] != name83s[j]) {
                                match = 0;
                                break;
                            }
                        }
                        if (match) {
                            uint16_t target_cluster = entries[i].first_cluster;
                            if (fat16_directory_entry_is_open(lba + s, (uint8_t)i)) {
                                return FAT16_BUSY;
                            }
                            if (entries[i].attributes & FAT_ATTR_DIRECTORY) {
                                if (target_cluster >= 2 &&
                                    !fat16_dir_cluster_is_empty(target_cluster)) {
                                    return -1;
                                }
                            }
                            entries[i].filename[0] = (char)0xE5;
                            if (fat16_publish_deleted_sector(lba + s, buffer, original) < 0) {
                                return -1;
                            }
                            if (target_cluster >= 2) {
                                fat16_free_chain(target_cluster);
                                if (blockcache_sync() != 0) {
                                    serial_printf("[fat16_delete_file] detached subdirectory chain "
                                                  "cleanup did not sync\n");
                                }
                            }
                            return 0;
                        }
                    }
                }
                cur = fat16_read_fat_entry(cur);
            }
            return -1;
        }
    }

    char name83[11];
    fat16_filename_to_83(filename, name83);

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0)
            return -1;
        uint8_t original[512];
        memcpy(original, buffer, sizeof(original));

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00)
                return -1; /* End of dir */
            if ((unsigned char)entries[i].filename[0] == 0xE5)
                continue;
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;

            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }

            if (match) {
                uint16_t target_cluster = entries[i].first_cluster;
                if (fat16_directory_entry_is_open(fs.root_dir_start + sector, (uint8_t)i)) {
                    return FAT16_BUSY;
                }
                if (entries[i].attributes & FAT_ATTR_DIRECTORY) {
                    if (target_cluster >= 2 && !fat16_dir_cluster_is_empty(target_cluster)) {
                        return -1;
                    }
                }

                entries[i].filename[0] = (char)0xE5;
                if (fat16_publish_deleted_sector(fs.root_dir_start + sector, buffer, original) <
                    0) {
                    return -1;
                }
                if (target_cluster >= 2) {
                    fat16_free_chain(target_cluster);
                    if (blockcache_sync() != 0) {
                        serial_printf(
                            "[fat16_delete_file] detached root chain cleanup did not sync\n");
                    }
                }
                return 0;
            }
        }
    }
    return -1;
}

/**
 * fat16_is_dir - Check if a name refers to a directory in the root dir
 *
 * @return 1 if it's a directory, 0 if not found or not a dir
 */
int fat16_is_dir(const char *dirname) {
    if (!fat16_initialized || !dirname || dirname[0] == '\0')
        return 0;

    char name83[11];
    fat16_filename_to_83(dirname, name83);

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0)
            return 0;

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00)
                return 0;
            if ((unsigned char)entries[i].filename[0] == 0xE5)
                continue;
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;
            if (!(entries[i].attributes & FAT_ATTR_DIRECTORY))
                continue;

            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }
            if (match)
                return 1;
        }
    }
    return 0;
}

/**
 * fat16_mkdir - Create a subdirectory in the FAT16 root directory
 *
 * Allocates a cluster, initialises it with '.' and '..' entries, and
 * writes a ATTR_DIRECTORY entry into the root directory.
 *
 * @param dirname: Directory name (8.3 style)
 * @return 0 on success, -1 on error
 */
int fat16_mkdir(const char *dirname) {
    if (!fat16_initialized || !dirname || dirname[0] == '\0')
        return -1;

    char name83[11];
    fat16_filename_to_83(dirname, name83);

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;

    /* First pass: check for existing entry with same name and find free slot */
    int free_sector = -1;
    int free_index = -1;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0)
            return -1;

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00) {
                /* End-of-directory marker - record free slot and stop scan */
                if (free_sector < 0) {
                    free_sector = (int)sector;
                    free_index = i;
                }
                goto scan_done;
            }
            if ((unsigned char)entries[i].filename[0] == 0xE5) {
                if (free_sector < 0) {
                    free_sector = (int)sector;
                    free_index = i;
                }
                continue;
            }
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;

            /* Check name match (file OR directory) */
            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }
            if (match)
                return -1; /* Already exists */
        }
    }
scan_done:
    if (free_sector < 0)
        return -1; /* Root directory full */

    uint32_t allocation_cursor = 2u;
    uint16_t cluster = fat16_alloc_cluster(&allocation_cursor);
    if (cluster == 0)
        return -1;
    if (blockcache_sync() != 0) {
        fat16_release_unpublished_chain(cluster);
        return -1;
    }

    /* Initialize directory contents before publishing the root entry. */
    uint32_t lba = fat16_cluster_to_lba(cluster);
    for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster; s++) {
        uint8_t contents[512];
        memset(contents, 0, sizeof(contents));
        if (s == 0u) {
            fat16_dir_entry_t *dot = (fat16_dir_entry_t *)contents;

            memset(dot[0].filename, ' ', 8);
            memset(dot[0].ext, ' ', 3);
            dot[0].filename[0] = '.';
            dot[0].attributes = FAT_ATTR_DIRECTORY;
            dot[0].first_cluster = cluster;

            memset(dot[1].filename, ' ', 8);
            memset(dot[1].ext, ' ', 3);
            dot[1].filename[0] = '.';
            dot[1].filename[1] = '.';
            dot[1].attributes = FAT_ATTR_DIRECTORY;
            dot[1].first_cluster = 0;
        }
        if (blockcache_write(lba + s, contents) != 0) {
            fat16_release_unpublished_chain(cluster);
            return -1;
        }
    }
    if (blockcache_sync() != 0) {
        fat16_release_unpublished_chain(cluster);
        return -1;
    }

    /* Publish the root entry only after its FAT and data are durable. */
    {
        uint32_t root_lba = fs.root_dir_start + (uint32_t)free_sector;
        uint8_t buffer[512];
        if (blockcache_read(root_lba, buffer) != 0) {
            fat16_release_unpublished_chain(cluster);
            return -1;
        }
        uint8_t original[512];
        memcpy(original, buffer, sizeof(original));
        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        fat16_dir_entry_t *e = &entries[free_index];
        if (e->filename[0] != 0x00 && (unsigned char)e->filename[0] != 0xE5) {
            fat16_release_unpublished_chain(cluster);
            return -1;
        }
        int was_end_marker = e->filename[0] == 0x00;

        memset(e, 0, sizeof(fat16_dir_entry_t));
        for (int j = 0; j < 8; j++)
            e->filename[j] = name83[j];
        for (int j = 0; j < 3; j++)
            e->ext[j] = name83[8 + j];
        e->attributes = FAT_ATTR_DIRECTORY;
        e->first_cluster = cluster;
        e->file_size = 0;

        if (was_end_marker && free_index + 1 < 16) {
            entries[free_index + 1].filename[0] = 0x00;
        }
        if (fat16_publish_directory_sector(root_lba, buffer, original, cluster) < 0) {
            return -1;
        }
    }

    return 0;
}

/**
 * fat16_list_root - List root directory
 *
 * @return Number of files listed
 */
int fat16_list_root(void) {
    if (!fat16_initialized) {
        fat16_print("No FAT16 filesystem mounted\n");
        return -1;
    }

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    int file_count = 0;

    fat16_print("Files in /disk:\n");

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0) {
            return -1;
        }

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00) {
                return file_count;
            }

            if ((unsigned char)entries[i].filename[0] == 0xE5) {
                continue;
            }

            // Skip volume labels and directories
            if (entries[i].attributes & (FAT_ATTR_VOLUME_ID | FAT_ATTR_DIRECTORY)) {
                continue;
            }

            // Print filename
            fat16_print("  ");
            for (int j = 0; j < 8; j++) {
                if (entries[i].filename[j] != ' ') {
                    fat16_putchar(entries[i].filename[j]);
                }
            }

            if (entries[i].ext[0] != ' ') {
                fat16_putchar('.');
                for (int j = 0; j < 3; j++) {
                    if (entries[i].ext[j] != ' ') {
                        fat16_putchar(entries[i].ext[j]);
                    }
                }
            }

            fat16_print(" (");
            fat16_print_int(entries[i].file_size);
            fat16_print(" bytes)\n");

            file_count++;
        }
    }

    return file_count;
}

/**
 * fat16_enumerate_root - Enumerate root directory entries via callback
 *
 * Calls the callback for each valid file/directory entry in the root
 * directory.  The callback receives the human-readable filename (with
 * extension), size, attributes, and user context pointer.
 *
 * @param callback: Function called for each entry
 * @param ctx:      Opaque pointer forwarded to callback
 * @return Number of entries enumerated, or -1 on error
 */
int fat16_enumerate_root(fat16_enum_callback_t callback, void *ctx) {
    if (!fat16_initialized || !callback) {
        return -1;
    }

    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    int count = 0;

    for (uint32_t sector = 0; sector < root_dir_sectors; sector++) {
        uint8_t buffer[512];
        if (blockcache_read(fs.root_dir_start + sector, buffer) != 0) {
            return -1;
        }

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buffer;
        for (int i = 0; i < 16; i++) {
            if (entries[i].filename[0] == 0x00) {
                return count; /* End of directory */
            }
            if ((unsigned char)entries[i].filename[0] == 0xE5) {
                continue; /* Deleted entry */
            }
            /* Skip volume labels */
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID) {
                continue;
            }

            /* Build human-readable name: "FILENAME.EXT" */
            char name[13];
            int pos = 0;

            /* Copy base name, trim trailing spaces */
            for (int j = 0; j < 8; j++) {
                if (entries[i].filename[j] != ' ') {
                    char ch = entries[i].filename[j];
                    /* Convert to lowercase for display */
                    if (ch >= 'A' && ch <= 'Z')
                        ch = (char)(ch - 'A' + 'a');
                    name[pos++] = ch;
                }
            }

            /* Append extension if present */
            if (entries[i].ext[0] != ' ') {
                name[pos++] = '.';
                for (int j = 0; j < 3; j++) {
                    if (entries[i].ext[j] != ' ') {
                        char ch = entries[i].ext[j];
                        if (ch >= 'A' && ch <= 'Z')
                            ch = (char)(ch - 'A' + 'a');
                        name[pos++] = ch;
                    }
                }
            }
            name[pos] = '\0';

            int ret = callback(name, entries[i].file_size, entries[i].attributes, ctx);
            count++;
            if (ret != 0)
                return count;
        }
    }

    return count;
}

/**
 * fat16_enumerate_subdir - Enumerate entries inside a subdirectory
 *
 * Finds the named directory in the root dir, then walks its cluster chain
 * calling the callback for each valid entry (skips '.' and '..').
 *
 * @param dirname:  Directory name (8.3 compatible)
 * @param callback: Called per entry
 * @param ctx:      Passed through to callback
 * @return Number of entries enumerated, -1 on error
 */
int fat16_enumerate_subdir(const char *dirname, fat16_enum_callback_t callback, void *ctx) {
    if (!fat16_initialized || !dirname || !callback)
        return -1;

    char name83[11];
    fat16_filename_to_83(dirname, name83);

    /* Find the directory entry in root dir */
    uint32_t root_dir_sectors =
        ((uint32_t)fs.root_dir_entries * 32 + fs.bytes_per_sector - 1) / fs.bytes_per_sector;
    uint16_t dir_cluster = 0;
    int found = 0;

    for (uint32_t sector = 0; sector < root_dir_sectors && !found; sector++) {
        uint8_t buf[512];
        if (blockcache_read(fs.root_dir_start + sector, buf) != 0)
            return -1;

        fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buf;
        for (int i = 0; i < 16 && !found; i++) {
            if (entries[i].filename[0] == 0x00)
                goto search_done;
            if ((unsigned char)entries[i].filename[0] == 0xE5)
                continue;
            if (!(entries[i].attributes & FAT_ATTR_DIRECTORY))
                continue;
            if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                continue;

            int match = 1;
            for (int j = 0; j < 11; j++) {
                if (entries[i].filename[j] != name83[j]) {
                    match = 0;
                    break;
                }
            }
            if (match) {
                dir_cluster = entries[i].first_cluster;
                found = 1;
            }
        }
    }
search_done:
    if (!found)
        return -1;

    /* Walk the cluster chain and enumerate entries */
    int count = 0;
    uint16_t cur = dir_cluster;

    while (cur >= 2 && cur < FAT16_EOC_MIN) {
        uint32_t lba = fat16_cluster_to_lba(cur);

        for (uint32_t s = 0; s < (uint32_t)fs.sectors_per_cluster; s++) {
            uint8_t buf2[512];
            if (blockcache_read(lba + s, buf2) != 0)
                return -1;

            fat16_dir_entry_t *entries = (fat16_dir_entry_t *)buf2;
            for (int i = 0; i < 16; i++) {
                if (entries[i].filename[0] == 0x00)
                    return count;
                if ((unsigned char)entries[i].filename[0] == 0xE5)
                    continue;
                if (entries[i].attributes & FAT_ATTR_VOLUME_ID)
                    continue;

                /* Skip '.' and '..' */
                if (entries[i].filename[0] == '.' &&
                    (entries[i].filename[1] == ' ' || entries[i].filename[1] == '.'))
                    continue;

                /* Build human-readable name */
                char name[13];
                int pos = 0;
                for (int j = 0; j < 8; j++) {
                    if (entries[i].filename[j] != ' ') {
                        char ch = entries[i].filename[j];
                        if (ch >= 'A' && ch <= 'Z')
                            ch = (char)(ch - 'A' + 'a');
                        name[pos++] = ch;
                    }
                }
                if (entries[i].ext[0] != ' ') {
                    name[pos++] = '.';
                    for (int j = 0; j < 3; j++) {
                        if (entries[i].ext[j] != ' ') {
                            char ch = entries[i].ext[j];
                            if (ch >= 'A' && ch <= 'Z')
                                ch = (char)(ch - 'A' + 'a');
                            name[pos++] = ch;
                        }
                    }
                }
                name[pos] = '\0';

                int ret = callback(name, entries[i].file_size, entries[i].attributes, ctx);
                count++;
                if (ret != 0)
                    return count;
            }
        }

        cur = fat16_read_fat_entry(cur);
    }

    return count;
}
