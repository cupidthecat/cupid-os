"""Check readback of HomeFS snapshots with and without a sparse tail."""

from pathlib import Path
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch


GUEST_TOOLS = Path(__file__).resolve().parents[1] / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST_TOOLS), *sys.path]):
    from check_guest_runtime import HOMEFS_MAGIC, compare_homefs_files, write_homefs


def sparse_snapshot(size: int, stored_size: int) -> bytes:
    name = b"disk.img"
    return b"".join((
        struct.pack("<III", HOMEFS_MAGIC, 2, 2),
        struct.pack("<IIIII", 0xFFFFFFFF, 1, 0, 0, 0),
        struct.pack("<IIIII", 0, 0, size, len(name), stored_size),
        name,
        b"ABC",
    ))


class GuestHomefsSnapshotTests(unittest.TestCase):
    def test_only_restorable_trees_can_verify_a_guest_product(self):
        root = (0xffffffff, 1, b"")
        product = (0, 0, b"result")
        directory = (0, 1, b"folder")
        cases = (
            (), ((0xffffffff, 0, b""),), ((0xffffffff, 1, b"name"),),
            (root, product, (0, 2, b"other")), (root, product, (1, 0, b"child")),
            (root, product, directory, directory), (root, directory, (0, 0, b"folder")),
            (root, *((index, 1, b"d") for index in range(33))),
            *((root, product, (0, 0, name)) for name in (b"", b".", b"..", b"a/b", b"a\0b", b"n" * 128)),
        )
        for version in (1, 2):
            for records in cases:
                with self.subTest(version=version, last=records[-1:] if records else ()):
                    data = bytearray(struct.pack("<III", HOMEFS_MAGIC, version, len(records)))
                    for parent, kind, name in records:
                        data += struct.pack("<IIII", parent, kind, 0, len(name))
                        if version == 2:
                            data += bytes(4)
                        data += name
                    with self.assertRaisesRegex(ValueError, "HOMEFS.SYS"):
                        compare_homefs_files(bytes(data), {})

    def test_directory_cannot_verify_as_an_empty_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            snapshot, empty = root / "homefs.sys", root / "empty"
            empty.touch()
            write_homefs(snapshot, ((b"output/file", b""),))
            with self.assertRaisesRegex(ValueError, "directory"):
                compare_homefs_files(snapshot.read_bytes(), {"output": empty})

    def test_fixture_paths_follow_the_same_name_and_depth_limits_as_restore(self):
        with tempfile.TemporaryDirectory() as directory:
            snapshot = Path(directory) / "homefs.sys"
            leaf = b"\xff" * 127
            longest = b"/".join([b"d"] * 31 + [leaf])
            write_homefs(snapshot, ((longest, b""),))
            original = snapshot.read_bytes()
            self.assertEqual(compare_homefs_files(original, {}), {})
            for bad in (b"x" * 128, b"a\0b", b"d/" + longest):
                with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, "HomeFS fixture path"):
                    write_homefs(snapshot, ((bad, b""),))
                self.assertEqual(snapshot.read_bytes(), original)

    def test_dense_snapshot_round_trips(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            snapshot = root / "homefs.sys"
            image = root / "disk.img"
            image.write_bytes(b"ABC\0")
            write_homefs(snapshot, ((b"disk.img", image.read_bytes()),))
            self.assertEqual(compare_homefs_files(snapshot.read_bytes(), {"disk.img": image}),
                             {"disk.img": b"ABC\0"})

    def test_sparse_snapshot_restores_implicit_zeroes(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "disk.img"
            expected = b"ABC" + bytes(13)
            image.write_bytes(expected)
            self.assertEqual(compare_homefs_files(sparse_snapshot(16, 3), {"disk.img": image}),
                             {"disk.img": expected})
            image.write_bytes(expected[:-1] + b"X")
            with self.assertRaisesRegex(ValueError, "differs from the checked file"):
                compare_homefs_files(sparse_snapshot(16, 3), {"disk.img": image})

    def test_rejects_stored_bytes_beyond_the_logical_size(self):
        with self.assertRaisesRegex(ValueError, "invalid HOMEFS.SYS file size"):
            compare_homefs_files(sparse_snapshot(2, 3), {})

    def test_rejects_a_truncated_backed_prefix(self):
        with self.assertRaisesRegex(ValueError, "truncated HOMEFS.SYS entry"):
            compare_homefs_files(sparse_snapshot(16, 3)[:-1], {})


if __name__ == "__main__":
    unittest.main()
