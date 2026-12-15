"""Exercise the active HomeFS save code with a small allocator and FAT source sink."""

import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

from tests.checkout import source_file
from tests.c_source_spelling import c_block


ROOT = Path(__file__).resolve().parents[1]
FUNCTIONS = (
    ("int", "homefs_reserved_component"),
    ("int", "homefs_valid_name_bytes"),
    ("int", "homefs_checked_add_u32"),
    ("homefs_node_t *", "homefs_alloc_node"),
    ("void", "homefs_release_data"),
    ("void", "homefs_free_node"),
    ("homefs_node_t *", "homefs_find_child"),
    ("int", "homefs_reserve_blocks"),
    ("uint8_t *", "homefs_data_at"),
    ("uint32_t", "homefs_data_span"),
    ("int", "homefs_node_ensure_capacity"),
    ("void", "homefs_mark_dirty"),
    ("int", "homefs_count_nodes"),
    ("int", "homefs_collect_nodes"),
    ("int", "homefs_prepare_snapshot"),
    ("bool", "homefs_next_snapshot_part"),
    ("int", "homefs_read_snapshot"),
    ("void", "homefs_clear_fs"),
    ("bool", "homefs_read_exact"),
    ("int", "homefs_load_data"),
    ("int", "homefs_deserialize"),
    ("int", "homefs_flush"),
    ("int", "homefs_read"),
    ("int", "homefs_write_locked"),
    ("homefs_node_t *", "homefs_existing_parent"),
    ("int", "homefs_replace_locked"),
    ("int", "homefs_replace"),
)
PREAMBLE = r"""
#define _CRT_SECURE_NO_WARNINGS
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VFS_MAX_NAME 128u
#define VFS_TYPE_FILE 0u
#define VFS_TYPE_DIR 1u
#define VFS_OK 0
#define VFS_EINVAL -22
#define VFS_EBUSY -16
#define VFS_ENOENT -2
#define VFS_ENOSPC -28
#define VFS_EIO -5
#define VFS_EISDIR -21
#define SNAPSHOT_LIMIT 256u
#define TEST_BLOCK_BYTES (64u * 1024u)

static unsigned lock_depth, attempts, live_allocations;
static uint32_t allocation_limit = SNAPSHOT_LIMIT;
static uint32_t fat_read_limit = UINT32_MAX;
static int blocks_before_failure = -1;
static bool inject_write_failure;
static uint32_t pending_size, saved_size;
static uint8_t committed[4u * TEST_BLOCK_BYTES], pending[4u * TEST_BLOCK_BYTES];

static bool blockcache_guard_enter(void) { lock_depth++; return true; }
static void blockcache_guard_leave(bool locked) {
    assert(locked && lock_depth > 0u);
    lock_depth--;
}
static void *kmalloc(uint32_t size) {
    assert(lock_depth == 1u);
    if (size > allocation_limit || (size == TEST_BLOCK_BYTES && blocks_before_failure == 0))
        return NULL;
    if (size == TEST_BLOCK_BYTES && blocks_before_failure > 0)
        blocks_before_failure--;
    void *data = malloc(size);
    if (data)
        live_allocations++;
    return data;
}
static void kfree(void *data) {
    if (data) {
        assert(live_allocations > 0u);
        live_allocations--;
        free(data);
    }
}
#define serial_printf(...)

typedef struct {
    const uint8_t *data;
    uint32_t file_size;
    uint32_t position;
} fat16_file_t;

static int fat16_read(fat16_file_t *file, void *buffer, uint32_t count) {
    if (count > file->file_size - file->position || count > fat_read_limit - file->position)
        return -1;
    memcpy(buffer, file->data + file->position, count);
    file->position += count;
    return (int)count;
}

typedef int (*fat16_read_source_t)(void *context, void *data, uint32_t count);
static int fat16_write_reserved_file(const char *name, uint32_t size,
                                    fat16_read_source_t read_source, void *context);
"""
FIXTURE = r"""
static homefs_t *active_fs;

static int fat16_write_reserved_file(const char *name, uint32_t size,
                                    fat16_read_source_t read_source, void *context) {
    const uint32_t chunks[] = {1u, 14u, 503u, 512u, 75u};
    assert(strcmp(name, "HOMEFS.SYS") == 0);
    assert(size <= sizeof(pending) && size > SNAPSHOT_LIMIT);
    assert(lock_depth == 1u && !active_fs->dirty);
    attempts++;
    bool locked = blockcache_guard_enter();
    assert(homefs_flush(active_fs) == VFS_OK);
    blockcache_guard_leave(locked);
    assert(lock_depth == 1u);

    pending_size = 0u;
    for (size_t i = 0u; pending_size < size; i++) {
        uint32_t count = chunks[i % (sizeof(chunks) / sizeof(chunks[0]))];
        if (count > size - pending_size)
            count = size - pending_size;
        assert(read_source(context, pending + pending_size, count) == (int)count);
        pending_size += count;
        if (inject_write_failure && pending_size >= 1024u)
            return -1;
    }
    uint8_t extra;
    assert(read_source(context, &extra, 1u) < 0);
    memcpy(committed, pending, size);
    saved_size = size;
    return (int)size;
}

static int write_snapshot(const char *path) {
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(committed, 1u, saved_size, file) == saved_size);
    return fclose(file);
}

static int check_block_snapshot(const char *path) {
    static uint8_t payload[2u * TEST_BLOCK_BYTES + 17u], readback[sizeof(payload)];
    for (uint32_t i = 0u; i < sizeof(payload); i++)
        payload[i] = (uint8_t)(i % 251u);
    homefs_node_t directory = {.type = VFS_TYPE_DIR};
    homefs_node_t file = {.name = "image", .parent = &directory};
    directory.children = &file;
    homefs_t fs = {.root = &directory};
    homefs_handle_t handle = {.node = &file, .fs = &fs};
    active_fs = &fs;
    allocation_limit = TEST_BLOCK_BYTES;
    bool locked = blockcache_guard_enter();
    assert(homefs_write_locked(&handle, payload, 8192u) == 8192 && file.data && !file.blocks);
    assert(homefs_write_locked(&handle, payload + 8192u, sizeof(payload) - 8192u) == (int)sizeof(payload) - 8192);
    assert(!file.data && file.block_count == 3u);
    handle.position = TEST_BLOCK_BYTES - 1u;
    assert(homefs_write_locked(&handle, "XYZ", 3u) == 3);
    memcpy(payload + TEST_BLOCK_BYTES - 1u, "XYZ", 3u);
    handle.position = sizeof(payload) + 8191u;
    assert(homefs_write_locked(&handle, "\0", 1u) == 1);
    assert(file.size == sizeof(payload) + 8192u && file.stored_size == sizeof(payload));
    allocation_limit = SNAPSHOT_LIMIT;
    assert(homefs_flush(&fs) == VFS_OK);
    homefs_release_data(&file);
    assert(!live_allocations);

    allocation_limit = TEST_BLOCK_BYTES;
    homefs_t restored = {0};
    fat16_file_t source = {.data = committed, .file_size = saved_size};
    assert(homefs_deserialize(&restored, &source) == VFS_OK);
    handle.node = restored.root->children;
    handle.position = 0u;
    assert(handle.node->block_count == 3u);
    assert(homefs_read(&handle, readback, sizeof(readback)) == (int)sizeof(readback));
    assert(memcmp(payload, readback, sizeof(readback)) == 0);
    memset(readback, 0xff, 8192u);
    assert(homefs_read(&handle, readback, 8192u) == 8192);
    for (uint32_t i = 0u; i < 8192u; i++)
        assert(readback[i] == 0u);
    homefs_node_t *original_root = restored.root;
    unsigned original_allocations = live_allocations;
    source.position = 0u;
    fat_read_limit = TEST_BLOCK_BYTES + 64u;
    assert(homefs_deserialize(&restored, &source) == VFS_EIO);
    assert(restored.root == original_root && live_allocations == original_allocations);
    homefs_clear_fs(&restored);
    assert(!live_allocations);
    blockcache_guard_leave(locked);
    return write_snapshot(path);
}

static int check_block_allocation_failure(void) {
    homefs_node_t file = {0};
    homefs_t fs = {0};
    homefs_handle_t handle = {.node = &file, .fs = &fs};
    allocation_limit = TEST_BLOCK_BYTES;
    bool locked = blockcache_guard_enter();
    assert(homefs_write_locked(&handle, "old", 3u) == 3);
    uint8_t *original_data = file.data;
    handle.position = TEST_BLOCK_BYTES + 4u;
    unsigned original_allocations = live_allocations;
    blocks_before_failure = 1;
    assert(homefs_write_locked(&handle, "X", 1u) == VFS_ENOSPC);
    assert(file.data == original_data && !file.blocks && file.size == 3u && file.stored_size == 3u);
    assert(live_allocations == original_allocations && memcmp(file.data, "old", 3u) == 0);

    blocks_before_failure = -1;
    assert(homefs_write_locked(&handle, "X", 1u) == 1);
    uint8_t **original_blocks = file.blocks;
    uint32_t original_size = file.size;
    original_allocations = live_allocations;
    handle.position = 5u * TEST_BLOCK_BYTES;
    blocks_before_failure = 1;
    assert(homefs_write_locked(&handle, "Y", 1u) == VFS_ENOSPC);
    assert(file.blocks == original_blocks && file.block_count == 2u && file.size == original_size);
    assert(file.stored_size == original_size && live_allocations == original_allocations);
    assert(memcmp(file.blocks[0], "old", 3u) == 0 && file.blocks[1][4] == 'X');
    homefs_release_data(&file);
    assert(!live_allocations);
    blockcache_guard_leave(locked);
    return 0;
}

int main(int argc, char **argv) {
    assert(argc == 3);
    if (strcmp(argv[1], "blocks") == 0)
        return check_block_snapshot(argv[2]);
    if (strcmp(argv[1], "allocation-failure") == 0)
        return check_block_allocation_failure();
    static uint8_t asset[8192], product[12288];
    memset(asset, 'A', sizeof(asset));
    memset(product, 'B', sizeof(product));
    bool sparse = strcmp(argv[1], "sparse") == 0;
    homefs_node_t root = {.type = VFS_TYPE_DIR};
    homefs_node_t dir = {.name = "project", .type = VFS_TYPE_DIR, .parent = &root};
    homefs_node_t empty = {.name = "empty", .parent = &dir};
    homefs_node_t input = {.name = "input", .parent = &dir, .data = asset,
                          .size = sizeof(asset), .stored_size = sizeof(asset)};
    homefs_node_t output = {.name = "product", .parent = &root, .data = product,
                            .size = sparse ? 7u * sizeof(product) : sizeof(product),
                            .stored_size = sizeof(product)};
    root.children = &dir;
    dir.children = &empty;
    empty.next = &input;
    dir.next = &output;
    homefs_t fs = {.root = &root, .dirty = true};
    active_fs = &fs;

    if (strcmp(argv[1], "replace") == 0) {
        allocation_limit = UINT32_MAX;
        assert(homefs_replace(&fs, "project/edit", "one", 3u) == 3);
        homefs_node_t *edited = homefs_find_child(&dir, "edit", 4u);
        assert(edited && attempts == 1u && !fs.dirty);
        assert(homefs_replace(&fs, "project/edit", "one", 3u) == 3);
        assert(attempts == 1u && !fs.dirty);
        edited->open_count = 1u;
        assert(homefs_replace(&fs, "project/edit", "two", 3u) == VFS_EBUSY);
        edited->open_count = 0u;
        inject_write_failure = true;
        assert(homefs_replace(&fs, "project/edit", "two", 3u) == VFS_EIO);
        assert(attempts == 2u && !fs.dirty && !lock_depth);
        assert(homefs_find_child(&dir, "edit", 4u) == edited);
        assert(edited->size == 3u && memcmp(edited->data, "one", 3u) == 0);
        inject_write_failure = false;
        assert(homefs_replace(&fs, "project/edit", "", 0u) == 0);
        edited = homefs_find_child(&dir, "edit", 4u);
        assert(edited && edited->size == 0u && attempts == 3u && !fs.dirty);
        homefs_free_node(edited);
        assert(!live_allocations);
        return 0;
    }

    if (strcmp(argv[1], "invalid") == 0) {
        input.stored_size++;
        bool locked = blockcache_guard_enter();
        assert(homefs_flush(&fs) == VFS_ENOSPC);
        assert(lock_depth == 1u && attempts == 0u && fs.dirty);
        blockcache_guard_leave(locked);
        return 0;
    }

    if (strcmp(argv[1], "retry") == 0) {
        inject_write_failure = true;
        memcpy(committed, "old", 3u);
        saved_size = 3u;
        bool locked = blockcache_guard_enter();
        assert(homefs_flush(&fs) == VFS_EIO);
        assert(lock_depth == 1u && attempts == 1u && fs.dirty);
        assert(saved_size == 3u && memcmp(committed, "old", 3u) == 0);
        blockcache_guard_leave(locked);
        inject_write_failure = false;
    }

    bool locked = blockcache_guard_enter();
    assert(homefs_flush(&fs) == VFS_OK);
    assert(lock_depth == 1u && !fs.dirty);
    blockcache_guard_leave(locked);
    return write_snapshot(argv[2]);
}
"""


def native_fixture(directory: Path) -> Path:
    source = source_file(ROOT, "src/kernel/fs/homefs/homefs.cc").read_text(encoding="utf-8")
    first = source.index("#define HOMEFS_MAGIC")
    last = source.index("typedef struct {\n    homefs_t *fs;\n    int status;")
    parts = [PREAMBLE, source[first:last]]
    for result, name in FUNCTIONS:
        space = "" if result.endswith("*") else " "
        start = source.rindex(f"static {result}{space}{name}(")
        signature = source[start:source.index("{", start)].rstrip()
        definition = source[start:]
        first, end = c_block(definition, signature)
        parts.append(definition[first:end])
    parts.append(FIXTURE)
    fixture = directory / "contract.c"
    fixture.write_text("\n".join(parts), encoding="utf-8")

    compiler = shutil.which("clang" if os.name == "nt" else "cc")
    if compiler is None:
        raise AssertionError("Native HomeFS contract compiler is unavailable")
    runner = directory / ("contract.exe" if os.name == "nt" else "contract")
    subprocess.run([compiler, "-std=c11", "-Wall", "-Wextra", "-Werror",
                    fixture, "-o", runner], check=True, timeout=30)
    return runner


def expected_snapshot(sparse: bool) -> bytes:
    nodes = (
        (0xFFFFFFFF, 1, b"", b"", 0),
        (0, 1, b"project", b"", 0),
        (1, 0, b"empty", b"", 0),
        (1, 0, b"input", b"A" * 8192, 8192),
        (0, 0, b"product", b"B" * 12288, 86016 if sparse else 12288),
    )
    parts = [struct.pack("<III", 0x31465348, 2 if sparse else 1, len(nodes))]
    for parent, kind, name, contents, size in nodes:
        parts.append(struct.pack("<IIII", parent, kind, size, len(name)))
        if sparse:
            parts.append(struct.pack("<I", len(contents)))
        parts.extend((name, contents))
    return b"".join(parts)


class HomefsPublicationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory(prefix="cupid-homefs-publication-")
        cls.addClassCleanup(directory.cleanup)
        cls.scratch = Path(directory.name)
        cls.runner = native_fixture(cls.scratch)

    def check_snapshot(self, mode: str, sparse: bool = False) -> None:
        output = self.scratch / (mode + ".sys")
        subprocess.run([self.runner, mode, output], check=True, timeout=15)
        self.assertEqual(output.read_bytes(), expected_snapshot(sparse))

    def test_replace_publishes_once_and_rolls_back_on_failure(self):
        subprocess.run([self.runner, "replace", self.scratch / "unused.sys"], check=True, timeout=15)

    def test_streams_dense_records_with_small_allocations(self):
        self.check_snapshot("dense")

    def test_streams_sparse_records_and_retains_the_logical_size(self):
        self.check_snapshot("sparse", sparse=True)

    def test_keeps_the_previous_snapshot_if_the_writer_fails(self):
        self.check_snapshot("retry")

    def test_rejects_invalid_lengths_before_the_writer(self):
        subprocess.run([self.runner, "invalid", self.scratch / "invalid.sys"], check=True, timeout=15)
        self.assertFalse((self.scratch / "invalid.sys").exists())

    def test_writes_and_restores_a_file_across_blocks(self):
        output = self.scratch / "blocks.sys"
        subprocess.run([self.runner, "blocks", output], check=True, timeout=15)
        payload = bytearray(index % 251 for index in range(2 * 65536 + 17))
        payload[65535:65538] = b"XYZ"
        prefix = struct.pack("<III", 0x31465348, 2, 2)
        prefix += struct.pack("<IIIII", 0xFFFFFFFF, 1, 0, 0, 0)
        prefix += struct.pack("<IIIII", 0, 0, len(payload) + 8192, 5, len(payload))
        self.assertEqual(output.read_bytes(), prefix + b"image" + payload)

    def test_allocation_failure_leaves_existing_buffers_intact(self):
        subprocess.run([self.runner, "allocation-failure", self.scratch / "unused.sys"],
                       check=True, timeout=15)


if __name__ == "__main__":
    unittest.main()
