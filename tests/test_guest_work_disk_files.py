"""Read back the files staged by the host's checked tools on a guest work disk."""

from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch


GUEST = Path(__file__).resolve().parents[1] / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST), *sys.path]):
    from check_guest_runtime import create_disk, read_disk_file


class WorkDiskFilesTests(unittest.TestCase):
    def test_readback_uses_persisted_directory_entries_and_file_lengths(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "boot").mkdir()
            (root / "kernel").mkdir()
            (root / "boot/boot.bin").write_bytes(bytes(2560))
            (root / "kernel/kernel.bin").write_bytes(b"kernel fixture")
            source = root / "asset"
            payload = bytes(range(256)) * 25 + b"end"
            source.write_bytes(payload)
            image = root / "work.img"
            create_disk(image, f"{source}:/release/a0", production_root=root, disk_mib=32)
            # Verification must work on a read-only release, including under a
            # privileged test account that can bypass filesystem permissions.
            open_path = Path.open

            def open_read_only(path, mode="r", *args, **kwargs):
                if path == image and mode != "rb":
                    raise PermissionError("read-only disk image")
                return open_path(path, mode, *args, **kwargs)

            with patch.object(Path, "open", open_read_only):
                self.assertEqual(read_disk_file(image, "/release/a0"), payload)
                for path in ("/release/a1", "/release", "/release/a0/other"):
                    with self.subTest(path=path), self.assertRaisesRegex(ValueError, "FAT16"):
                        read_disk_file(image, path)
