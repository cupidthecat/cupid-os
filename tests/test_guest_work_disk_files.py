"""Read back the files staged by the host's checked tools on a guest work disk."""

from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch


GUEST = Path(__file__).resolve().parents[1] / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST), *sys.path]):
    from check_guest_runtime import FAT_START_LBA, Fat16Image, create_disk, read_disk_file


class WorkDiskFilesTests(unittest.TestCase):
    def test_checkout_uses_staged_bootloader_and_kernel(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, contents in (
                ("toolchain/shared/ctool.cc", b""),
                ("build/seed/boot/boot.bin", bytes(2560)),
                ("build/seed/kernel/kernel.bin", b"kernel fixture"),
            ):
                path = root / name
                path.parent.mkdir(parents=True)
                path.write_bytes(contents)
            source = root / "asset"
            source.write_bytes(b"checkout fixture")
            image = root / "work.img"
            create_disk(image, f"{source}:/asset", production_root=root, disk_mib=32)
            self.assertEqual(read_disk_file(image, "/asset"), source.read_bytes())

    def test_fragmented_file_uses_bounded_reads_and_reports_a_short_extent(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for name, contents in (("boot/boot.bin", bytes(2560)), ("kernel/kernel.bin", b"kernel")):
                target = root / name
                target.parent.mkdir()
                target.write_bytes(contents)
            image = root / "work.img"
            create_disk(image, production_root=root, disk_mib=32)
            payload = bytes(range(251)) * 9000 + b"tail"
            with Fat16Image(image, FAT_START_LBA) as disk:
                disk.write_file("/target", b"first cluster")
                disk.write_file("/other", b"gap")
                disk.write_file("/target", payload)
            open_path = Path.open
            for short in (False, True):
                reads = []

                def open_image(path, mode):
                    stream = open_path(path, mode)
                    observed = Mock(wraps=stream)

                    def read(count):
                        reads.append(count)
                        data = stream.read(count)
                        return data[:-1] if short and count == 1024 * 1024 else data

                    observed.read.side_effect = read
                    return observed

                with self.subTest(short=short), patch.object(Path, "open", open_image):
                    if short:
                        with self.assertRaisesRegex(ValueError, "truncated FAT16 cluster"):
                            read_disk_file(image, "/target")
                    else:
                        self.assertEqual(read_disk_file(image, "/target"), payload)
                    self.assertLessEqual(len(reads), 8)
                    self.assertEqual(max(reads), 1024 * 1024)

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
