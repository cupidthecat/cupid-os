# Desktop and guest build timings

On December 14, 2026, I ran headless QEMU under WSL with four virtual CPUs,
512 MiB of RAM, an IDE disk and USB input. The timer started when QEMU
launched. I used the USB mouse attachment in the serial log as the boot
milestone. Two runs of the earlier disk took 36.4 and 47.6 seconds. The
rebuilt editable disk reached that point in 11.3 and 12.6 seconds.

## What changed

- The shell indexes declarations by name. Local bindings still shadow outer
  ones. Terminal sends input to the interactive `cc` reader until it exits.
- The P-256 field multiplier folds high limbs using the curve prime. All 62
  boot checks ran. The host test compares products against Python integers.
- A HomeFS editor save publishes one snapshot. A failed write restores the
  old node. An unchanged save on a clean tree skips publication. The first
  version still took about 20 seconds with PIO. With QEMU PIIX3 DMA and
  cached FAT entry updates, a changed file took about 2.1 seconds. The
  snapshot still writes about 41 MiB under the kernel lock.
- Paint copies the bounds of a pencil stroke. VGA tracks up to 12 separate
  regions before falling back to a full copy. During a three-second drag,
  QEMU screen captures changed about 52 times per second before and 61
  after. Host scaling and physical display refresh were outside this test.

## Recheck the image

Build with `make`. Run `cc` in Terminal, enter `1+1;`, exit, and run `ls`.
Repeat with Ctrl+D. Open `/home/project/src/apps/paint/paint.cc` in File
Manager. It took 1.85 seconds from Enter to the editor's open message.
Scroll down and back up, edit, save and type again. USB and PS/2 input
both passed. For a byte comparison on a disposable copy, run

```sh
python3 bootstrap/guest/check_guest_release_runtime.py cupidos.img \
  --notepad-source src/apps/paint/paint.cc --timeout 180
```

The undo and save check matched all 50,146 bytes. The kernel passed strict
flattening, all 16 artifact size checks and the build graph audit. The
host and guest builds produced all six tools. The checked seeds stayed
unchanged.

The shared output buffer now clears only bytes promised to callers as
zero. Emitting 32 MiB one byte at a time took 0.128 seconds of CPU time
at the median of three runs, down from 0.426 seconds. In a separate native
comparison, CupidObj flattened the kernel in 19 ms versus 26 ms. CupidC,
CupidASM, CupidDis and CupidLD showed small or mixed changes on short
inputs. The resulting bytes matched. A full guest rebuild was not timed.
