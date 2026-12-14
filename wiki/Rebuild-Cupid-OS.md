# Rebuild Cupid OS inside Cupid OS

Run `make run` on the host to boot the editable work disk. Open Terminal with
`Ctrl+Alt+T`. Save your edits under `/home/project`. The installed
CupidBuild at `/disk/b` reads `cupidbuild.job` in the current directory.
Edit the paths in [Source layout](Source-Layout). For example, change
`/home/project/src/apps/paint/paint.cc` to update Paint on the next boot.

| What changed | Where to run `exec /disk/b` | Result |
| --- | --- | --- |
| One kernel or driver file | [Set up a small plan](#check-a-kernel-change) in `/home/parts` | Object files for inspection |
| Kernel, drivers, boot code, Doom or embedded files | `/home/project` | `build/cupidos.img` |
| A user program | `/home/project/src/user` | `build/cat.elf`, `build/hello.elf`, `build/ls.elf` |
| A compiler or build tool | `/home/project/bootstrap/guest/selfhost` | Six executables under `build` |

## Build a bootable release

After editing a file such as `/home/project/src/kernel/fs/ramfs/ramfs.cc`, save it
and run these commands in Terminal.

```text
cd /home/project
exec /disk/b
```

This rebuilds the full project. CupidASM assembles the boot and kernel
code. CupidC compiles the kernel, drivers and Doom. CupidLD links once
to locate the symbols and again after CupidC compiles the generated
symbol table. CupidDis checks the code and CupidObj produces the flat
kernel. CupidBuild writes the 200 MiB release to
`/home/project/build/cupidos.img`.

The checkout's `kernel-project.job` selects the layout, temporary
objects, image size and staged assets. `objects tmp` places intermediate
objects in RAM. Omit that line to keep them in `build` after reboot.
To build just the bootable prefix, omit both `image 200` and
`stage disk-assets`. That produces `build/disk-prefix.img` without
a populated FAT16 volume. Keep both lines for the normal release.

Wait for `[cupidbuild-guest] build complete` on the serial console and
for the command to finish. The running kernel stays in memory. [Boot the
new disk](#boot-the-result) to try the change.

## Check a kernel change

Use a separate plan to compile just the files you are editing. The
following example builds RAMFS, assembles the interrupt stubs and saves
a disassembly. It leaves the release and the checkout's plan alone.

Run `mkdir /home/parts` once. Start `ed` with no filename for each of
the next four blocks. Enter each line exactly. A dot ends text entry.
`wq` saves the file and exits Ed.

**1. Choose the steps.** Each operation takes one job filename.

```text
a
compile-list
kernel.job
assemble
isr.job
disassemble
inspect.job
.
wq /home/parts/cupidbuild.job
```

**2. Copy the kernel compiler options.** The first three commands read
the layout into Ed and keep only the lines between `kernel` and `end`.
The original layout stays on disk.

```text
r /home/project/bootstrap/guest/kernel.layout
1,/^kernel$/d
/^end$/,$d
1i
root /home/project
.
$a
sources
/kernel/fs/ramfs.cc
/home/parts/ramfs.o
.
wq /home/parts/kernel.job
```

The job uses the name from the kernel layout. The guest reads
`src/kernel/fs/ramfs/ramfs.cc` under the selected root using the map in
`bootstrap/host/source-paths.txt`.
For another kernel file or driver, use its path from the `objects`
section of `kernel.layout`. Add one source line and one distinct output
line per file after `sources`. Keep each list to 256 pairs or fewer.

**3. Assemble the interrupt stubs.** This job takes full guest paths.

```text
a
/home/project/src/kernel/cpu/isr.asm
/home/parts/isr.o
.
wq /home/parts/isr.job
```

**4. Inspect the object.**

```text
a
/home/parts/isr.o
/home/parts/isr.txt
elf32
.
wq /home/parts/inspect.job
```

Run the plan from Terminal. Repeat after saving a source change.

```text
cd /home/parts
exec /disk/b
ls
ed /home/parts/isr.txt
```

In Ed, type `1,5p` to see the start of the report and `q` to exit.
Expect `ramfs.o`, `isr.o` and `isr.txt` in this directory. For a C-only
check, keep just the first two lines of `cupidbuild.job`, skip steps
3 and 4 and omit the command that opens `isr.txt`. Use the full release build to link your changes.
It compiles the original sources again and ignores scratch objects.
If you kept the other objects, you can also [relink after a RAMFS edit](Relink-a-Kernel).

## Compile a Doom module

Doom uses different options. Start a fresh `ed` session for this job.

```text
r /home/project/bootstrap/guest/kernel.layout
1,/^doom-tree$/d
/^end$/,$d
1i
root /home/project
.
$a
sources
/kernel/doom/src/i_video.cc
/home/parts/i_video.o
.
wq /home/parts/doom.job
```

Open `ed /home/parts/cupidbuild.job` and append the step.

```text
$a
compile-list
doom.job
.
wq
```

Run `exec /disk/b` again in `/home/parts`. For a file marked
`doom-compat` in the layout, copy that section instead of `doom-tree`.
Keep the options for each group in a separate job.

## Rebuild the tools

Each tool has a guest directory under `/home/project/toolchain`.
For example, CupidASM handles assembly jobs in
`cupidasm/guest/cupidasm_guest.cc`. All six tools use the job reader
in `shared/guest/guest_job.cc`. The build jobs live in
`bootstrap/guest/selfhost` under the project root.

Run the first two commands and wait for the build to finish. The
`selfhost/build` directory now holds CupidC, CupidASM, CupidDis,
CupidLD, CupidObj and CupidBuild. The last two commands use the newly
compiled worker to build the OS.

```text
cd /home/project/bootstrap/guest/selfhost
exec /disk/b
cd /home/project
exec bootstrap/guest/selfhost/build/cupidbuild.elf
```

For a quicker check of the new worker, build and run a user program.

```text
cd /home/project/src/user
exec /home/project/bootstrap/guest/selfhost/build/cupidbuild.elf
exec build/hello.elf
```

## Boot the result

Shut down the VM after the save finishes. On the host, run the following
from the repository root. Use the path to the work disk you edited.
Choose a fresh output name if you want to keep an earlier release.

```sh
python3 bootstrap/guest/export_guest_file.py build/guest-engine/checkout.img /home/project/build/cupidos.img build/guest-engine/release.img
qemu-system-i386 -m 512M -boot c -drive file=build/guest-engine/release.img,format=raw,if=ide -device piix3-usb-uhci -device usb-ehci -device usb-kbd -device usb-mouse -serial stdio
```

On Windows, use `python` in place of `python3`. The export copies the
image that Cupid OS built. Keep the original work disk for editing.
To carry your edits, new kernel and rebuilt worker onto another source
disk, [publish the next work disk](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#publish-the-next-source-work-disk-inside-cupid-os).

## Time a full rebuild

For the full check, start with a fresh editable disk and a host release
built from the same sources and assets. Use a new work directory each time.

```sh
python3 bootstrap/guest/check_guest_checkout.py --fixed-point build/guest-engine/checkout.img --reference-release cupidos.img --work-directory build/guest-engine/timed-run --timeout 43200
```

The checker shows how long each boot, command and disk comparison takes.
It counts completed HomeFS saves and reports peak QEMU memory on Linux.
It compares both disks byte for byte and runs `hello.elf` on the new
work disk. If the guest misses keystrokes, add `--key-pause 2.2`.

## If a build stops

- **Wrong job or missing plan.** Check the current directory with `pwd`.
  If the local plan is missing, the worker looks for `/home/cupidbuild.job`.
- **Invalid request.** Use LF line endings, no blank lines and one field
  per line. Keep operation and job lines in pairs.
- **Stopped at a job.** Check the first diagnostic above that message
  on the serial console. Earlier outputs may still exist. Fix the input
  and rerun the plan before trusting them.
- **Changes missing after boot.** Check that you edited the source under
  `/home/project`, built the release and booted the exported image.
  Files under `/tmp` disappear at reboot.
