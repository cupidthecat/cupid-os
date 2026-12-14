# Carry edits to the next work disk

Use this when you want to boot a changed kernel and keep editing its
sources inside Cupid OS. The guest builds the images. The host copies
them out after shutdown. In Notepad, open `/docs/22DISK.ctxt` for the
guest steps.

| File | Where it lives | What it contains |
| --- | --- | --- |
| `cupidos.img` | Host checkout root after a default build | 384 MiB editable disk |
| `build/seed/cupidos.img` | Host checkout after a release build | 200 MiB release for comparison |
| `/home/project/build/cupidos.img` | Guest HomeFS | Newly built release |
| `/home/project/build/checkout.sys` | Guest HomeFS | Archive of the selected project files |
| `/home/project/build/work.img` | Guest HomeFS | Next editable disk, including the new worker |

## Start with a copy

Stop QEMU first. Run these commands on Linux or WSL from the checkout.
Choose a fresh directory so an earlier export stays intact.

```sh
mkdir work-test
cp cupidos.img work-test/start.img
qemu-system-i386 -m 512M -smp 4 -cpu max -boot c \
  -drive file=work-test/start.img,format=raw,if=ide \
  -device piix3-usb-uhci -device usb-ehci -device usb-kbd -device usb-mouse -serial stdio
```

Use a writable image for this session. QEMU snapshot mode discards
writes on exit. If you edit the default image directly, stop the VM
before another host build touches it. [Host builds](Host-Builds)
explains when Make saves a changed image.

## Build with the new worker

Save edits below `/home/project`. In Terminal, run each command after
the previous command returns.

```text
cd /home/project/bootstrap/guest/selfhost
exec /disk/b
cd /home/project
exec bootstrap/guest/selfhost/build/cupidbuild.elf
sync
```

The first invocation uses the installed worker. The second uses the
worker you just built. Check for `[cupidbuild-guest] build complete`
on the serial console. Shut down after the save finishes.

## Export the release

Run on the host. The exporter reads an absolute path under `/home`,
recreates any zero-filled tail and replaces the destination file.
Choose an unused destination.

```sh
python3 bootstrap/guest/export_guest_file.py work-test/start.img \
  /home/project/build/cupidos.img work-test/release.img
```

For an unchanged rebuild from identical sources and assets, compare
with `cmp build/seed/cupidos.img work-test/release.img`. For an edited
build, boot a copy and exercise the change. Keep the exported release.
It contains the new kernel, while the running work disk still boots
the old one.

## Pack and publish

Boot `work-test/start.img` again. Once you have verified the export,
remove the guest's release file to free HomeFS space. Keep the kernel,
bootloader and rebuilt tools in place.

```text
rm /home/project/build/cupidos.img
cd /home/project/bootstrap/guest/workdisk
exec ../selfhost/build/cupidbuild.elf
exec build/checkout.elf
```

Wait for `[checkout] wrote /home/project/build/checkout.sys`. A failed
archive can leave a previous file in place. After a successful write,
run the publisher.

```text
cd publish
exec ../../selfhost/build/cupidbuild.elf
sync
```

Shut down and export the new disk.

```sh
python3 bootstrap/guest/export_guest_file.py work-test/start.img \
  /home/project/build/work.img work-test/next.img
```

Boot a copy of `next.img` with the same QEMU options. Check an edited
file and run the [user build](Rebuild-Cupid-OS). Keep the original
until both checks pass.

## Where did my file go?

- **Present in the checkout, missing from the next disk.** The guest
  archiver reads `bootstrap/guest/workdisk/files.lst`. Add new paths
  relative to `/home/project`, once each, with a final LF.
- **Present on disk, absent from the kernel.** The archive list carries
  files. The kernel layout selects build inputs. Check the source role
  and logical name in `bootstrap/guest/kernel.layout`.
- **Missing from a fresh host-built checkout.** The host starts with
  `bootstrap/guest/workdisk/source-files.lst`. Packaging creates
  `files.lst` and `publish/assets.lst` in the guest. The latter pairs
  the archive with `/homefs.sys`, the rebuilt worker with `/b` and each
  staged asset with its FAT path.
- **No room during publication.** Check the free space needed for both
  the old and replacement files. See [HomeFS saves](Runtime-behavior#why-a-save-needs-free-space).

For an automated comparison, see [Release checks](Release-checks).
For a small kernel edit, see [Relink a kernel](Relink-a-Kernel).
