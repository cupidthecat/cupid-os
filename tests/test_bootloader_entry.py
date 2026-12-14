import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[1]
QEMU = shutil.which("qemu-system-i386")

# The first MBR moves aside, loads the real boot sector and gives it a
# nonzero DS. An INT 13h hook reports the disk number stage 1 passes back.
PROBE_SOURCE = """[org 0x0600]
[bits 16]
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x9000
    mov si, 0x7c00
    mov di, 0x0600
    mov cx, 256
    rep movsw
    jmp 0:relocated
relocated:
    mov si, packet
    mov ah, 0x42
    int 0x13
    jc stop
    mov word [0x004c], disk_read
    mov word [0x004e], 0
    mov ax, 0x0100
    mov ds, ax
    jmp 0:0x7c00
disk_read:
    mov al, dl
    out 0xe9, al
stop:
    xor ax, ax
    out 0xf4, ax
    jmp $
packet:
    db 0x10, 0
    dw 1, 0x7c00, 0
    dq 1
times 510-($-$$) db 0
    dw 0xaa55
"""


@unittest.skipUnless(QEMU, "QEMU is required for the BIOS entry check")
class BootloaderEntryTests(unittest.TestCase):
    def test_bios_boot_drive_survives_a_nonzero_data_segment(self):
        windows = os.name == "nt"
        seed = "i386-windows" if windows else "i386-linux"
        executable = "cupidasm.exe" if windows else "cupidasm.elf"
        assembler = REPO_ROOT / "bootstrap/seeds" / seed / executable
        with tempfile.TemporaryDirectory(prefix="cupid-boot-entry-") as directory:
            root = Path(directory)
            probe_source = root / "probe.asm"
            probe_source.write_text(PROBE_SOURCE, encoding="ascii")
            probe = root / "probe.bin"
            boot = root / "boot.bin"
            for source, output in ((probe_source, probe), (REPO_ROOT / "src/boot/boot.asm", boot)):
                result = subprocess.run(
                    (assembler, "-f", "bin", source, "-o", output),
                    capture_output=True, text=True, timeout=30, check=False,
                )
                self.assertEqual(result.returncode, 0, result.stderr)

            image = root / "boot-entry.img"
            image.write_bytes(probe.read_bytes() + boot.read_bytes())
            trace = root / "drive.bin"
            result = subprocess.run(
                (QEMU, "-m", "32M", "-drive", f"file={image},format=raw",
                 "-snapshot", "-display", "none", "-serial", "none",
                 "-chardev", f"file,id=trace,path={trace}",
                 "-device", "isa-debugcon,iobase=0xe9,chardev=trace",
                 "-device", "isa-debug-exit,iobase=0xf4,iosize=0x04"),
                capture_output=True, text=True, timeout=30, check=False,
            )
            self.assertEqual(result.returncode, 1, result.stderr)
            self.assertEqual(trace.read_bytes(), b"\x80")


if __name__ == "__main__":
    unittest.main()
