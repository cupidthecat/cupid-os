"""Exercise the kernel FAT16 directory API against an in-memory partition."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests.checkout import include_flags, source_file

ROOT = Path(__file__).resolve().parents[1]
DRIVER = r"""
#include "fat16.h"
#include "blockcache.h"
#include "string.h"
#include "serial.h"
#include "kernel.h"

#define SECTORS 8
static unsigned char disk[SECTORS][512];
static int unreadable = -1;
static char names[3][13];
static int seen, stop;

void print(const char *s) {}
void print_int(uint32_t n) {}
void putchar(char c) {}
void serial_printf(const char *fmt, ...) {}
int blockcache_read(uint32_t lba, void *buf) {
    if (lba >= SECTORS || (int)lba == unreadable) return -1;
    memcpy(buf, disk[lba], 512);
    return 0;
}
int blockcache_write(uint32_t lba, const void *buf) {
    if (lba >= SECTORS) return -1;
    memcpy(disk[lba], buf, 512);
    return 0;
}
int blockcache_read_run(uint32_t lba, uint32_t count, void *buf) {
    for (uint32_t i = 0; i < count; i++)
        if (blockcache_read(lba + i, (uint8_t *)buf + i * 512)) return -1;
    return 0;
}
int blockcache_write_run(uint32_t lba, uint32_t count, const void *buf) {
    for (uint32_t i = 0; i < count; i++)
        if (blockcache_write(lba + i, (const uint8_t *)buf + i * 512)) return -1;
    return 0;
}
int blockcache_read_le16(uint32_t lba, uint32_t offset, uint16_t *value) {
    uint8_t buf[512];
    if (offset > 510u || blockcache_read(lba, buf)) return -1;
    memcpy(value, buf + offset, 2);
    return 0;
}
int blockcache_write_le16(uint32_t lba, uint32_t offset, uint16_t value) {
    uint8_t buf[512];
    if (offset > 510u || blockcache_read(lba, buf)) return -1;
    memcpy(buf + offset, &value, 2);
    return blockcache_write(lba, buf);
}

int blockcache_sync(void) { return 0; }

static void entry(int sector, int slot, const char *name, uint8_t attrs, uint16_t cluster) {
    fat16_dir_entry_t *item = (fat16_dir_entry_t *)disk[sector] + slot;
    memcpy(item->filename, name, 8);
    memcpy(item->ext, name + 8, 3);
    item->attributes = attrs;
    item->first_cluster = cluster;
    item->file_size = 17;
}

static int collect(const char *name, uint32_t size, uint8_t attr, void *ctx) {
    if (seen >= 3 || size != 17 || ctx != &seen) { seen = -1; return 1; }
    for (int i = 0; i < 13; ++i) {
        names[seen][i] = name[i];
        if (!name[i]) break;
    }
    ++seen;
    return stop;
}

int main(void) {
    mbr_t *mbr = (mbr_t *)disk[0];
    mbr->signature = 0xaa55;
    mbr->partitions[0].type = FAT16_TYPE_2;
    mbr->partitions[0].lba_start = 1;
    fat16_boot_sector_t *boot = (fat16_boot_sector_t *)disk[1];
    boot->bytes_per_sector = 512;
    boot->reserved_sectors = boot->num_fats = boot->sectors_per_cluster = 1;
    boot->sectors_per_fat = 1;
    boot->root_dir_entries = 16;
    boot->total_sectors_16 = SECTORS - 1;
    ((uint16_t *)disk[2])[2] = 3;
    ((uint16_t *)disk[2])[3] = FAT16_EOC_MAX;
    entry(3, 0, "VOLUME     ", FAT_ATTR_VOLUME_ID, 0);
    entry(3, 1, "EXAMPLESBIN", FAT_ATTR_DIRECTORY, 2);
    entry(3, 2, "README  TXT", FAT_ATTR_ARCHIVE, 0);
    entry(4, 0, ".          ", FAT_ATTR_DIRECTORY, 2);
    entry(4, 1, "..         ", FAT_ATTR_DIRECTORY, 0);
    entry(4, 2, "ONE        ", FAT_ATTR_ARCHIVE, 0);
    for (int i = 3; i < 16; ++i) disk[4][i * 32] = 0xe5;
    entry(5, 0, "LONGNAMEEXT", FAT_ATTR_ARCHIVE, 0);
    if (fat16_init() != 0) return 1;
    if (!fat16_is_dir("examples.bin") || fat16_is_dir("examples.bad") ||
        fat16_is_dir("readme.txt")) return 2;
    if (fat16_enumerate_root(collect, &seen) != 2 || seen != 2 ||
        strcmp(names[0], "examples.bin") || strcmp(names[1], "readme.txt")) return 3;
    seen = 0;
    if (fat16_enumerate_subdir("examples.bin", collect, &seen) != 2 || seen != 2 ||
        strcmp(names[0], "one") || strcmp(names[1], "longname.ext")) return 4;
    seen = 0;
    stop = 1;
    unreadable = 5;
    if (fat16_enumerate_subdir("examples.bin", collect, &seen) != 1 || seen != 1) return 5;
    seen = stop = 0;
    if (fat16_enumerate_subdir("examples.bin", collect, &seen) != -1 || seen != 1) return 6;
    seen = 0;
    unreadable = 2;
    if (fat16_enumerate_subdir("examples.bin", collect, &seen) != -1 || seen != 1) return 8;
    unreadable = 3;
    if (fat16_is_dir("examples.bin") || fat16_enumerate_root(collect, &seen) != -1 ||
        fat16_enumerate_subdir("examples.bin", collect, &seen) != -1) return 7;
    unreadable = -1;
    if (fat16_write_file("longname.bin", "abc", 3) != 3 ||
        fat16_write_file("longname.txt", "def", 3) != 3) return 9;
    if (fat16_delete_file("LONGNAME.BIN") || fat16_open("longname.bin")) return 10;
    fat16_file_t *file = fat16_open("LongName.Txt");
    char data[3];
    if (!file || fat16_read(file, data, 3) != 3 || memcmp(data, "def", 3)) return 11;
    if (fat16_close(file) || fat16_delete_file("longname.txt")) return 12;
    return 0;
}
"""


class FatDirectories(unittest.TestCase):
    def test_directory_walks_and_short_name_lookup(self):
        compiler = shutil.which("clang" if os.name == "nt" else "cc")
        self.assertIsNotNone(compiler)
        with tempfile.TemporaryDirectory() as tmp:
            main = Path(tmp) / "directory.cc"
            main.write_text(DRIVER, encoding="ascii")
            output = main.with_suffix(".exe" if os.name == "nt" else ".elf")
            flags = [compiler, "-x", "c", "-std=c11", "-ffreestanding",
                     "-Dsize_t=cupid_size_t", "-Dputchar=fat_putchar", "-O2"]
            for directory in ("drivers", "kernel/fs", "kernel/core", "kernel/cpu"):
                flags.extend(include_flags(ROOT, directory))
            source = source_file(ROOT, "src/kernel/fs/fat16/fat16.cc")
            subprocess.run([*flags, source, main, "-o", output], check=True, timeout=40)
            subprocess.run([output], check=True, timeout=5)
