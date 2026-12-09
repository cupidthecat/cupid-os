# Trying Cupid OS on Real Hardware

Cupid OS uses a 32-bit x86 BIOS bootloader. The tested desktop configuration
uses QEMU's standard VGA device. The bootloader sets the mode through Bochs
VBE I/O ports and reads the framebuffer address from a fixed PCI slot. Treat
a physical boot as an experiment and keep a copy of any disk you plan to use.
[Boot sequence](Architecture#boot-sequence)

> **Warning:** The install procedure overwrites the target disk's first sectors and partition table. Any existing data on the target is lost. Double-check the device path before running `dd`.

---

## 1. Hardware requirements

| Component | Requirement | Notes |
|-----------|-------------|-------|
| CPU | x86 with an FPU and SSE2 | The kernel runs in 32-bit protected mode. |
| Firmware | **Legacy BIOS** or **UEFI with CSM** | No pure-UEFI boot. CSM / "Legacy Boot" / "Other OS" must be enabled. |
| RAM | 512 MB recommended | Kernel identity-maps 0 - 512 MB; the initial heap is 256 MB and the JIT/AOT regions live below 32 MB. |
| Storage | Primary-channel ATA or USB mass storage | A SATA controller needs legacy IDE compatibility for ATA PIO. The default disk image is 200 MiB. |
| GPU | Bochs VBE at the PCI slot expected by the bootloader | QEMU's standard VGA device provides this interface. |
| Keyboard | PS/2 or USB HID | USB 1.1 / 2.0 keyboards work via the built-in UHCI + EHCI HID driver. |
| Mouse | PS/2 or USB HID | Same as keyboard. |
| NIC (optional) | Realtek RTL8139 or Intel E1000 | Anything else will not get networking. |
| Audio (optional) | AC'97 PCI or PC speaker on port 0x61 | No HDA driver. |
| SMP (optional) | ACPI MADT / Intel MP table | Up to 32 CPUs. |

What does **not** work:
- Pure-UEFI boot (no CSM)
- Secure Boot (must be disabled)
- AHCI-only controllers, NVMe, SCSI HBAs, RAID controllers
- Wi-Fi, Bluetooth, modern sound, GPU acceleration

---

## 2. Build the disk image on a Linux host

Build on Linux with GNU Make and the checked Cupid tools in the checkout.
[Host setup](Getting-Started)

```bash
git clone --branch bootstrap/cupid-self-hosting https://github.com/cupidthecat/cupid-os.git
cd cupid-os
make -j2 all
```

The build produces the 200 MiB MBR disk image `cupidos.img`.

```
LBA 0        MBR + Stage 1 bootloader
LBA 1-4      Stage 2 bootloader
LBA 5-20479  Reserved kernel area (loaded bytes are guarded by link.ld)
LBA 20480+   FAT16 partition (mounted as /disk; initial import source for /home)
```

Because the image already contains a real MBR + partition table, it can be written byte-for-byte to any disk that is at least `HDD_MB` in size.

Optional: seed FAT root before the image's first boot. The first homefs mount
imports these files into `/home`; later raw additions remain under `/disk`.

```bash
mcopy -o -i cupidos.img@@10485760 myfile.txt ::/myfile.txt
mdir  -i cupidos.img@@10485760 ::/
```

---

## 3. Pick the install target

Two common paths:

1. **USB stick** (recommended for first boot) - boot the machine off the stick, leave internal storage alone.
2. **Dedicated internal disk** - permanent install. Make sure nothing else on the machine needs it.

Both use the same procedure: `dd` the image to the whole device (not a partition).

### Identify the device

Plug in the target and find its node:

```bash
lsblk -o NAME,SIZE,MODEL,TRAN
# or
sudo dmesg | tail -20
```

You want the **whole device**, e.g. `/dev/sdb`, not `/dev/sdb1`. Confirm the size matches what you expect so you don't overwrite the wrong disk.

### Unmount anything already mounted from it

Unmount each mounted partition on the selected device. If `/dev/sdb1` is
the only mounted partition on your target, run this command.

```bash
sudo umount /dev/sdb1
```

---

## 4. Flash the image

```bash
sudo dd if=cupidos.img of=/dev/sdX bs=4M conv=fsync status=progress
sync
```

Replace `/dev/sdX` with the device node from step 3. `conv=fsync` + `sync` make sure the write reaches the disk before you pull the stick.

If the target disk is larger than the image, the extra space is unused.

---

## 5. BIOS / firmware setup

Enter firmware setup on the target machine (usually `Del`, `F2`, `F10`, or `Esc` at power-on) and set:

| Setting | Value |
|---------|-------|
| Boot mode | **Legacy** / **CSM** / **Other OS** |
| Secure Boot | **Disabled** |
| Fast Boot | **Disabled** (so USB devices enumerate before boot) |
| SATA mode | **IDE** or **Legacy** when using the primary ATA channel |
| USB Legacy Support | **Enabled** (lets the BIOS present USB HID as PS/2 until CupidOS takes over) |
| Boot order | Put the flashed device first |

Save and exit.

---

## 6. First boot

On the tested QEMU configuration, the kernel opens a 640×480 desktop with
a taskbar, icons, and mouse pointer. If physical hardware stays dark, use
COM1 to check whether the boot reached the kernel.

Open the **Terminal** icon and try:

```sh
sysinfo
mount
ls /home
ps
```

`mount` should list `/`, `/dev`, `/disk` (fat16), and `/home` (homefs).

On the very first boot CupidOS imports any existing FAT16 files into `homefs` and writes `HOMEFS.SYS`. Subsequent boots read `/home` straight from `HOMEFS.SYS`.

Always run `sync` before powering off, or you may lose writes that are still in the 64-entry block cache.

---

## 7. Serial console (optional but recommended)

The kernel logs subsystem initialization and panics to COM1 at 115200 8N1. A serial connection can reveal where a silent boot stopped.

1. Connect a USB-to-serial adapter from the target machine's COM1 header (or a PCI serial card) to the host.
2. On the host:

   ```bash
   sudo minicom -b 115200 -D /dev/ttyUSB0
   # or
   screen /dev/ttyUSB0 115200
   ```

3. Power on the target. You should see boot messages, driver probes, ATA IDENTIFY output, and so on.

For a silent boot, attach the serial connection and reboot. The kernel prints panic details there before halting.

---

## 8. Networking on real hardware

CupidOS only drives two NICs:

| Chip | PCI IDs | Notes |
|------|---------|-------|
| Realtek RTL8139 | `10ec:8139` | Common on PCI add-in cards. |
| Intel E1000 / 82540-series | `8086:100e`, `8086:100f`, `8086:1004` | Common on Intel desktop boards from 2000 to 2008. |

Check with `lspci -nn` from a live Linux system on the same machine. Other NICs, including the Realtek RTL8169, Intel I210/I219/I225, and Broadcom devices, do not have drivers in CupidOS, so networking will not start.

At runtime:

```sh
ifconfig        # show link + IP
ping 1.1.1.1
resolve example.com
```

DHCP has a static fallback configured at build time if your network has no DHCP server.

---

## 9. SMP notes

CupidOS discovers additional cores through the ACPI MADT when available, then falls back to the Intel MP table. After boot, run `ps` or `sysinfo` to check that the system found more than one CPU.

If only one CPU shows:
- ACPI might be disabled in firmware - re-enable it.
- The machine may have > 32 logical CPUs; CupidOS caps at 32 and ignores the rest.

---

## 10. Troubleshooting

### Black screen

Check COM1 for kernel startup messages. A GPU with a BIOS VBE mode list can
still lack the Bochs register interface the bootloader uses.

### `!` or a restart during boot

Both boot stages print `!` if a BIOS disk read fails. Check these first.
- Image was written to a partition (`/dev/sdb1`) instead of the whole device (`/dev/sdb`).
- The target disk is smaller than the image or the write failed.
- SATA controller is in a mode the ATA driver doesn't understand. Switch to IDE/legacy in firmware.

### Keyboard / mouse dead on the desktop
- Enable "USB Legacy Support" in firmware. Without it, USB HID is only alive after CupidOS's USB stack initializes, which takes ~1 s after boot - any input before then is dropped.
- If the keyboard is Bluetooth or has a proprietary dongle, it will not work; use a wired PS/2 or standard USB HID device.

### `ATA: no drive on primary channel`
- Check firmware for an IDE or legacy mode if the controller runs in AHCI or RAID mode.
- The target disk is on the secondary channel or on an add-in HBA. CupidOS only probes the primary ATA channel and any USB MSC devices.

### Clock is wrong
Check the firmware clock, then compare it with `date`. The RTC driver reads
the CMOS mode bit and handles both binary and BCD values.

### Power off
Run `sync` and wait for it to finish before using the hardware power switch.
The `reboot` command resets the system through the keyboard controller.

---

## 11. Restoring the disk afterwards

A CupidOS-flashed disk has a valid MBR partition table with one FAT16 partition. To reuse the disk for something else:

```bash
sudo wipefs -a /dev/sdX
sudo parted /dev/sdX mklabel gpt   # or msdos
```

Then repartition normally.

---

## See also

- [Getting Started](Getting-Started) - build and QEMU workflow
- [Disk Setup](Disk-Setup) - FAT16 layout and mtools recipes
- [Networking](Networking) - NIC drivers, sockets, DHCP/DNS
- [SMP](SMP) - multi-CPU discovery and scheduling
- [USB](USB) - UHCI/EHCI, HID, MSC, hubs
