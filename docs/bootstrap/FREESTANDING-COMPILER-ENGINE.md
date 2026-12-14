# Freestanding compiler engine

A loadable freestanding CupidC engine rebuilt all nine of its own objects,
then relinked to the same complete image. This ran in a native Linux harness
at the existing guest compiler arena address. Cupid OS also rebuilt and
relinked its thirteen-object standalone compiler. The rebuilt
executable ran inside Cupid OS and reproduced `ctool.o`.

## Build and verify

Run from the repository root. Linux, WSL and Windows use their own checked
CupidC and CupidLD seeds to build the same i386 ELF.

```sh
make -j4 -C bootstrap/guest
```

The module is `build/guest-engine/cupidc-engine.elf`. On Linux or WSL
with i386 execution enabled, run:

```sh
make -j4 -C bootstrap/guest check-linux
```

The check uses the same bounded image plan for the full engine and a small
ELF fixture with gaps and zero-fill. The loader checks the complete image
before copying it, then clears gaps and BSS. It rejects a short destination
before writing. Run `make -C bootstrap/guest check-load` for these checks and
the malformed ELF cases without the compiler replay.

The full check calls the loaded entry on a two-MiB Linux stack. It checks
the request ABI, a malformed source and the input size limit. Rejected
requests preserve a sentinel file. Successful requests return their job
allocations and reproduce all nine objects and the relinked ELF byte for byte.

Native Windows and WSL produced the same 2,486,352-byte module. Its SHA-256 is
`732dabe3f2086109c85661b9aa4c648188bee70dcc746bcb4e80bd62b658b9bd`.

## Package the compiler inputs

`make -j4 -C bootstrap/guest source-iso` builds
`build/guest-engine/engsrc.iso` through CupidBuild's checked ISO publisher.
CupidObj authors the candidate from a private copy of the engine, source
files and headers. CupidBuild verifies the candidate before it replaces the
public image. The ISO keeps the ELF at the root and each source file at its
repository-relative path.

Run `make -C bootstrap/guest check-source-iso` with xorriso installed.
It reads back all files, checks that an incomplete inventory leaves the
output intact, and verifies that an unchanged rebuild keeps its timestamp.

To inspect the ISO from Cupid OS, stage it onto a copy of an existing
system image:

```sh
cp cupidos.img build/guest-engine/engboot.img
python3 tools/hostbuild.py stage --image build/guest-engine/engboot.img \
  --fat-start-lba 20480 build/guest-engine/engsrc.iso:/engsrc.iso
```

Boot the copy and run `mount /disk/engsrc.iso /src`. The compiler entry is
available at `/src/cupidc-engine.elf`, and the sources are under
`/src/toolchain` and `/src/bootstrap/guest`. The standalone worker preserves
those logical paths while reading through the VFS mount.

## Standalone compiler executable

`make -j4 -C bootstrap/guest guest-compiler` links the engine and its
Cupid OS adapter as `build/guest-engine/cupidc-guest.elf`. The adapter reads
a source path and an output path from `/home/cupidc.job`. Those two lines
use LF endings. For example:

```text
/toolchain/ctool.cc
/home/ctool.o
```

The input is read through the `/src` mount and keeps its logical
`/toolchain/ctool.cc` path in the compiler. The output goes through the
home filesystem's rename operation after the compiler produces a complete
object. `make -C bootstrap/guest check-guest-compiler` runs the same
adapter and engine on Linux or WSL with a test syscall table. It checks
byte-for-byte output and rejects malformed requests and failed publication.

The executable needs a leased compiler arena, a two-MiB process stack and
worker cleanup before it can run in Cupid OS.
[Standalone program decision](../adr/0484-build-cupidc-as-a-standalone-guest-program.md)

To compile a group with the same profile, give the job a list path and a
HomeFS output ending in `.iso`. Put `bundle` on the third line and any profile
options below it. Each list entry has a logical source path and a root-level
ISO member ending in `.o`. The worker reads sources through `/src` and saves
the ISO after the group passes.

`check_guest_profile_runtime.py --all` checks all production compiler
profiles. The replay groups sources by profile and compares each saved ISO
and every object.

## Original Linux experiment

Checked CupidC compiled the unchanged core, ELF, x86, preprocessor, type,
frontend, IR and emitter sources with `--gnu --freestanding`. A small ninth
translation unit exposes the preprocess/parse/emit pipeline through an ordinary
toolchain job. CupidLD linked those objects at `0x01100000`, with no hosted
runtime or unresolved imports in the module.

The caller supplies the existing allocator, file and diagnostic callbacks.
The experimental version-one request occupies 156 bytes on i386. Invalid ABI,
request size or mismatched parser/preprocessor options leave the result
untouched. Accepted requests use the existing invocation transaction.

The Cupid-built Linux harness validates the ELF load ranges, maps the reserved
address range and calls the loaded engine. It compiles every engine source,
including the complete frontend, IR and emitter. Each resulting object matches
the checked compiler's object byte-for-byte. Relinking all nine reproduces the
whole first module.

| Check | Result |
| --- | --- |
| Frozen producer inputs | 114; snapshot unchanged |
| Complete object pairs | Nine identical |
| Complete module | 2,486,352 bytes; identical |
| Load span | 2,418,055 bytes within the nine-MiB compiler arena |
| Rejected requests | 54, followed by successful compilation |
| Tracked allocations remaining after each call | Zero |
| Largest tracked live allocation total | 95,309,779 bytes, compiling the frontend |
| Resumed harness/build time | 571.301 seconds |

The negative cases cover a wrong ABI, short request, language-mode mismatch,
GNU-mode mismatch, missing input and an insufficient source-byte limit.

The first harness build failed because the narrow hosted declarations do not
provide `exit`. The Linux-only harness now exits through the existing syscall
adapter. Compiler and production runtime sources did not change. The failed
command and original harness remain in the evidence.

## Worker stack and lifetime

The kernel's default process stack is 32 KiB. A second Linux harness calls the
unchanged engine on a separately mapped stack with inaccessible pages at both
ends. Compiling the full frontend faults on both four-KiB and 32-KiB stacks,
without publishing output. With two MiB, every one of the nine sources compiles
successfully. All objects and the complete relinked engine remain byte-identical,
all 54 request controls pass and tracked allocations return to zero.

The largest painted-stack write span is 48,028 bytes, during frontend compilation.
That measurement covers this workload's written bytes; it does not bound all
valid compiler inputs. The guarded run takes 536.090 seconds. Its stack-switch
trampoline belongs only to the Linux experiment. Guest integration must allocate
an actual process stack through the scheduler.

The guest ELF loader validates segments before copying and gives the
standalone worker its own lease at 30–34 MiB. The scheduler supplies the
two-MiB stack and reclaims live worker allocations after CPU detachment.
The ordinary external and legacy compiler arenas keep their own ownership.
The [worker decision](../adr/0485-lease-an-arena-for-the-compiler-worker.md)
records exit and interrupt behavior.

The scheduler now starts both process entry forms through an aligned
i386 cdecl trampoline. The first-dispatch contract checks the initial stack,
argument delivery, entry return, CPU detachment and deferred stack cleanup.
The [scheduler decision](../adr/0483-align-new-process-entry-stacks.md)
records the original mismatch and its repair.

The current kernel has about 980 KB of raw-image headroom and 493 KB before
its fixed stack. Embedding this engine would exceed those limits. The
standalone worker stays on disk and loads into its own compiler arena.

## Reproduce an in-guest compile

Build the kernel, compiler executable and source ISO with checked tools.
The runtime check starts a disposable four-vCPU QEMU guest, mounts the
source ISO and sends the compile requests through the terminal. It checks
that a missing source preserves the object already published.

```sh
make -j2 all
make -j4 -C bootstrap/guest guest-compiler source-iso
python3 bootstrap/guest/check_guest_runtime.py
```

Pass `--frontend` to add the complete frontend compile. This replay stages
the ISO in HomeFS and uses one vCPU with a 3,600-second phase deadline.
Use `--timeout` to set a different deadline.

A four-vCPU run rebuilt `ctool.o` and released the worker lease. The 41,864-byte
file read from the guest disk matches the checked host object. A subsequent
missing-source request preserved it. Its SHA-256 is
`b3c53624564e96d88100950babb28d768c40eb288195d958cdc4a7c4a5c0fa20`.
After the arena change, a fresh replay matched the current 41,804-byte
`ctool.o`, SHA-256
`fd735b2efc66fb954b60578559eb1acb84ba5cee0f1428ac9b4575a17d9c0e17`.
Through the Linux syscall fixture, the full frontend produced the same
1,024,260-byte object as the checked host compiler and released its allocations.
In Cupid OS, the instrumented worker completed the same object with the source
ISO mounted from HomeFS and a 3,600-second QEMU deadline. The persisted object
matched the checked host bytes with SHA-256
`247ef308ec75bd3079497bc97cbc4454b0e062675868bc8d982e611304addd87`.
Earlier runs expired at 900 and 1,800 seconds. The automated HomeFS replay
completed with both saved objects matching their checked references.

## Compile with production options

Add options after the source and output lines in `/home/cupidc.job`.
With options present, list all include roots in the intended search order.

| Job line | Effect |
| --- | --- |
| `include /kernel/core` | Search for quoted and angle headers |
| `angle /toolchain/hosted/i386-linux/include` | Search for angle headers |
| `define DEBUG=1` | Define a macro |
| `force /kernel/doom/dglibc_compat.h` | Process a header before the source |
| `doom` | Enable the hosted Doom compatibility rules |

The replay uses the checked kernel, Doom shim and vendored Doom profiles.
Each batch boots once for up to eight sources from one profile. Its source
ISO preserves the original paths. The replay compares each saved object
with the complete checked host object before passing it to a link.

```sh
make -C bootstrap/guest guest-compiler
python3 bootstrap/guest/check_guest_profile_runtime.py
```

Use `--production-root` to select a separate completed checked build.
Repeat `--source` to select other repository-relative sources from the
checked production profiles. Use `--all --capture-objects DIRECTORY` to
keep verified objects in a new directory, with their repository paths.
Each completed batch is saved as it finishes. The replay bounds the mount
wait and retries a missed mount once.

## Link objects inside Cupid OS

`make -C bootstrap/guest guest-linker` builds
`build/guest-engine/cupidld-guest.elf`. Stage it onto the guest disk as
`/cupld`. Put the output path, text base, entry symbol and ordered object
paths in `/home/cupidld.job`, then run `exec /disk/cupld`.

```text
/home/hello.elf
0x01c00000
_start
/home/hello.o
```

The base is `0x01c00000` for an ordinary executable or `0x01e00000` for a
worker. The linker and compiler share their VFS and allocation callbacks.
The completed ELF replaces the output through a rename within `/home`.

`make -C bootstrap/guest check-guest-linker` compares the fixed and script
layouts with the checked host tool. Twelve rejected requests preserve the
previous output. The host syscall fixtures also check exact-size allocation
reuse, recovery under heap pressure, and cleanup. The guest adapter caps the
cache at eight MiB and drains it before publishing a file or returning.
The four-vCPU QEMU run linked `hello.elf`, rejected a request targeting the kernel
stack and then ran the preserved ELF. Its 13,992 persisted bytes matched the
checked host link.

The source ISO includes both worker sources, their shared adapter,
`user/cupid.h` and `/src/bootstrap/guest/TOOLS.CTXT`. Its checked readback
matches 57 files and seven directories. The first relink used one guest
object and ten checked host objects. The current replay uses all thirteen
compiler objects from the guest.

## Rebuild the standalone compiler in Cupid OS

Use the corresponding `.cc` paths under `/toolchain` for the first eight
objects and `cupidobj.o`. The remaining sources are under `/bootstrap/guest`
in the source ISO. Pass each logical `.cc` path and its
`/home` output path in `/home/cupidc.job`, then run `exec /disk/cupcc`.
Once all objects are in `/home`, use this `/home/cupidld.job` and run
`exec /disk/cupld`.

```text
/home/rebuilt.elf
0x01e00000
cupidc_guest_run
/home/ctool.o
/home/elf32.o
/home/x86.o
/home/cupidc_pp.o
/home/cupidc_type.o
/home/cupidc_frontend.o
/home/cupidc_ir.o
/home/cupidc_emit.o
/home/cupidc_engine.o
/home/guest_job.o
/home/cupidc_guest.o
/home/cupidc_bundle.o
/home/cupidobj.o
```

The automated replay compiles those thirteen inputs in one job. It mounts
the saved object ISO inside Cupid OS and links the worker directly from it.
The ISO and every object matched. The saved 2,724,816-byte ELF matched the
checked worker and reproduced all 41,804 bytes of `ctool.o` in a fresh boot.

```sh
python3 bootstrap/guest/check_guest_compiler_self_host.py --production-root /path/to/checked/build
```

At `c8447942`, all eleven objects produced inside Cupid OS matched the
checked host objects. The complete 2,504,444-byte executable saved by the
guest linker matched the checked host ELF, SHA-256
`a2c0c9ff6f0cfb17c17e10cba4e0c5d567f0ba575d577e4baac7242c6cf0fe88`.
`exec /home/rebuilt.elf` then rebuilt `ctool.o` under a second name. All
41,864 bytes matched and both worker leases were released.

## Rebuild and run the peer workers

The guest starts with a fresh HomeFS. A read-only ISO supplies one compile
list and one link job for the selected worker. The guest copies the final
test request from FAT16 and runs the rebuilt executable. The replay
compares every object, the executable, and its output with the checked build.

```sh
make -C bootstrap/guest source-iso guest-media-build guest-build \
  guest-compiler guest-assembler guest-linker guest-object
python3 bootstrap/guest/check_guest_peer_self_host.py cupidc --production-root /path/to/checked/build
python3 bootstrap/guest/check_guest_peer_self_host.py cupidasm --production-root /path/to/checked/build
python3 bootstrap/guest/check_guest_peer_self_host.py cupidld --production-root /path/to/checked/build
python3 bootstrap/guest/check_guest_peer_self_host.py cupidobj --production-root /path/to/checked/build
python3 bootstrap/guest/check_guest_peer_self_host.py cupidbuild --production-root /path/to/checked/build --timeout 7200
```

The earlier peer replays rebuilt CupidASM from seven objects, including
CupidDis, and reproduced the checked ISR object. CupidLD rebuilt from
five objects and linked the checked `hello` ELF. CupidObj rebuilt from
five objects and wrapped the production JPEG into the checked object.

CupidBuild rebuilt all 27 objects and linked the 3,382,816-byte driver.
The rebuilt driver ran an assembly job and reproduced the checked ISR
object inside the same guest. This replay includes the shared FAT16
writer and name rules used by disk jobs. The project-layout version rebuilt
all 28 objects. The 3,396,968-byte ELF matched the checked driver, then
ran the assembly job and matched the 1,892-byte ISR object.

The read-only CupidLD replay matched all five worker objects, the
260,400-byte linker ELF, and the `hello` ELF it produced. The compiler
source ISO readback matched 58 files and seven directories.

The read-only CupidC replay matched all thirteen objects and the
2,729,140-byte compiler ELF. The rebuilt compiler ran in the same guest
and matched the 41,804-byte `ctool.o`.

## Run a build plan inside Cupid OS

`make -C bootstrap/guest guest-build` links the build operations into one
worker. Stage `cupidbuild-guest.elf` as `/b` on the FAT disk and run
`exec /disk/b`. Mount source at `/src` when the compiler needs it.

From your project directory, `exec /disk/b` opens `cupidbuild.job` there.
Put each operation and job path on a separate line. This plan compiles
an object and then links it.

```text
compile
jobs/hello.cj
link
jobs/hello.lj
```

The project plan accepts absolute paths too. If there is no local plan,
CupidBuild reads `/home/cupidbuild.job`, which takes absolute job paths.

Each step uses the same format as its standalone worker. The driver
validates up to 512 plan entries before starting, stops at the first
failure and saves each successful output atomically.

Use `/tmp` for intermediate files. The workers write and rename temporary
products in RAMFS. RAMFS allows writes up to 1 MiB per file. Use `/home`
for larger files and files the next boot should retain.

```sh
make -C bootstrap/guest check-guest-build
python3 bootstrap/guest/check_guest_build_runtime.py --production-root /path/to/checked/build
```

The QEMU replay assembled the ISR, generated the demo installation source,
compiled and linked `hello` through a temporary object, then ran the
executable. The four saved files matched the checked build. The Linux
contract rejected eleven invalid plans or failed steps.

The driver accepts `assemble` for an ELF object and `install` for kernel
installation source. It also accepts `raw`, `symbols`, `object` and `disk`.
The kernel plan assembles the bootloader, runs both links, generates and
compiles kernel symbols, flattens the final ELF, and saves the disk prefix.

```sh
python3 bootstrap/guest/check_guest_kernel_plan.py --production-root /path/to/checked/build
```

The replay stages the linker script and pass-one objects from the checked
build. It compares all seven outputs, extends the saved prefix to a
200 MiB disk, and boots it with four CPUs, TLS, e1000 and DHCP.

## Rebuild and run the user examples

Start with a completed OS build. Build the reference user programs and the
guest worker on the same host. On Windows, use `python` for the last command.

```sh
make -C user all
make -C bootstrap/guest guest-build
python3 bootstrap/guest/check_guest_user_runtime.py
```

The replay installs the user sources and their checked-in jobs in HomeFS.
It builds twice from that directory and runs all three executables. The
checker matches output, exit and image release to the PID assigned at
load, then compares the three objects and three executables with the host build.
Use `--production-root` to select a separate checked OS and user build.

## Relink the production kernel

Put `script` on the second line of `/home/cupidld.job` and the linker script
path on the third line. The remaining paths are the objects in link order.
CupidLD uses the same script parser and assertions as the checked host tool.

```text
/home/kernel.elf
script
/disk/link.ld
/disk/obj0/i000.o
```

From a completed checked Linux or WSL build, run the kernel replay.

```sh
make -C bootstrap/guest guest-compiler guest-linker guest-ksyms guest-object
python3 bootstrap/guest/check_guest_kernel_link.py
```

Repeat `--rebuild-source PATH` to compile selected inputs in Cupid OS
before linking. The replay checks each saved object against the host build
and uses the guest copy for both links. Paths are relative to the repository.
The replay with `--rebuild-source kernel/core/kernel.cc` matched both ELFs,
the symbol source and object, and the raw kernel. The resulting disk booted.

The replay gets the ordered inputs from the normal Make recipes. It stages
the checked pass-one objects and runs both links inside Cupid OS. Between
them, the guest generates and compiles the kernel symbol table. It flattens
the final ELF, compares the five saved artifacts, then boots a disk made
with the guest-produced raw kernel. `--production-root` selects another
completed checked build.

The symbol worker takes the pass-one ELF and output source paths, one per
line in `/home/cupidksyms.job`. Stage the worker as `/cupks` and run
`exec /disk/cupks`. CupidC reads an input under `/home` from HomeFS. Put
`ksyms.h` and `types.h` beside the generated source so the compiler can
resolve the quoted includes. `make -C bootstrap/guest check-guest-ksyms`
compares the source with checked CupidBuild and checks rejected jobs.

To rebuild the bootloader, stage `src/boot/boot.asm` as `/boot.asm` on the guest
disk. CupidASM writes the mixed-mode range map along with the raw image.

```text
as -f bin --map /home/boot.map -o /home/boot.bin /disk/boot.asm
dis --raw --range-map /home/boot.map --require-known /home/boot.bin
```

All 2,560 guest-produced bytes matched the checked bootloader. A rejected
assembly preserved the saved image and its map remained usable by CupidDis.

## Check raw boot assembly inside Cupid OS

Stage `cupidraw-guest.elf` as `/cupraw`. Put the source path, the HomeFS
output path and `bootloader` or `smp-trampoline` in `/home/cupidraw.job`,
one field per line. Run `exec /disk/cupraw`.

The worker sends CupidASM's ranges and control edges directly to CupidDis.
It checks instruction decoding and branch targets before publication. The
trampoline must also match the kernel's approved mixed-mode layout.

```sh
make -C bootstrap/guest guest-raw guest-object check-guest-raw
python3 bootstrap/guest/check_guest_raw_assembly_runtime.py --production-root /path/to/checked/build
```

The guest matched the checked bootloader and AP trampoline byte for byte.
A guest CupidObj job wrapped the trampoline into the checked 4,508-byte
kernel object.
A shifted trampoline was rejected and left the saved binary intact.

## Rebuild the kernel assembly objects

```sh
make -C bootstrap/guest guest-assembler
python3 bootstrap/guest/check_guest_assembly_runtime.py
```

The standalone CupidASM worker reads an input path and a `/home` output
path from `/home/cupidasm.job`. It uses case-sensitive symbols and the
source's declarations. The shell command keeps its kernel call bindings.
CupidDis checks the object before the worker saves it.

The guest reproduced both interrupt and context switch objects byte for
byte. The build now places them in `src/kernel/cpu/isr.o` and
`src/kernel/scheduler/context_switch.o`. A truncated instruction
failed inspection, and the saved ISR object kept its original bytes.
Add `--rebuild-assembly` to the kernel replay to use both guest objects
in both production links.

## Compile peer tool objects

`make -C bootstrap/guest peer-objects source-iso` builds checked host
references for the shared CupidASM, CupidDis and CupidObj cores and packages
their sources and headers. The guest compiler accepts `/toolchain/cupidasm.cc`,
`/toolchain/cupiddis.cc` and `/toolchain/cupidobj.cc` in the same job format.
Compare the resulting objects with the corresponding files in
`build/guest-engine`.

## Flatten an ELF image inside Cupid OS

Build the CupidObj worker with `make -C bootstrap/guest guest-object`. Stage
`build/guest-engine/cupidobj-guest.elf` as `/cupobj`. Put the ELF input and
the raw output path in `/home/cupidobj.job`.

```text
/disk/kern.elf
/home/kernel.bin
```

Run `exec /disk/cupobj`. The worker accepts ELF inputs up to 16 MiB, writes
the initialized load image, and releases its worker lease. On Linux or WSL,
`make -C bootstrap/guest check-guest-object` compares the output against the
checked hosted CupidObj and exercises rejected requests.

In a four-vCPU guest, the production ELF flattened to 9,507,492 bytes.
HomeFS readback matched the checked host output, SHA-256
`01f737eb769ec52948c8739e0fc9062f147a7e888b4b255576bc42c4acfdaf6b`.

## Wrap a kernel asset inside Cupid OS

Use the same CupidObj worker and add two lines to `/home/cupidobj.job`.
Choose `wrap` for binary data or `wrap-text` for text with normalized line
endings. The final line is the path from the repository root. It determines
the `_binary_*` symbols even when the staging filename differs.

```text
/disk/text.src
/home/text.o
wrap-text
/bin/ls.cc
```

Use `wrap-readonly` to put raw bytes in `.rodata`. The fourth line is the
explicit ELF symbol stem. The kernel uses `smp_trampoline` for the AP
startup image.

Use `wrap-jpeg` for sequential JPEG. CupidObj checks the stream. An
independent verifier checks the stream again and matches the ELF payload
and identity symbols against the input before HomeFS publishes it.

With a completed checked build, run the asset check on Linux or WSL.

```sh
python3 bootstrap/guest/check_guest_asset_runtime.py --production-root /path/to/checked/build
```

The saved `bin/ls.o` and `image.bmp.o` matched the checked objects. A request
with a parent path component left the existing `ls` object intact.
Use `check_guest_kernel_link.py --rebuild-assets` to feed all 183 asset
objects into both kernel links. With `--rebuild-disk`, the replay boots
the disk saved by the guest and runs the embedded `ls`.

### Bundle wrapped assets

For a batch, set the job's first line to a list file and the second to the
output ISO. Use `wrap-bundle` on the third. The list repeats four lines per
asset. Give the ISO member a root-level path. A one-entry list looks like this.

```text
/disk/text.src
/ls.o
wrap-text
/bin/ls.cc
```

CupidObj builds the entries and publishes the ISO after the whole list
passes. The Linux or WSL replay derives the list from the production Make
recipes. It matched the complete ISO and all 183 objects, including the JPEG.

```sh
python3 bootstrap/guest/check_guest_asset_bundle.py --production-root /path/to/checked/build
```

## Generate kernel installation sources inside Cupid OS

Build the installation worker and stage `cupidinstall-guest.elf` as
`/cupinst`. Run `exec /disk/cupinst` with the destination, kind and
repository path groups in `/home/cupidinstall.job`, one field per line.

```text
/home/demos_programs_gen.cc
demos
--demos
/demos/hello.asm
```

The `bin` request uses `--bin`, `--headers`, and `--browser`. The `docs`
request uses `--ctxt`, `--doc-assets`, and `--home-assets`. Keep each heading
in order, including empty groups. CupidObj uses the inventory to name the
embedded objects in the generated source.

```sh
make -C bootstrap/guest guest-install guest-compiler check-guest-install
python3 bootstrap/guest/check_guest_install_runtime.py --production-root /path/to/checked/build
```

The replay uses the installation recipes from Make. All three saved
sources and their CupidC objects matched the checked build byte for
byte. An invalid demo path preserved the preceding generated source.

## Build the disk template inside Cupid OS

Build the worker with `make -C bootstrap/guest guest-disk` and stage it
as `/cupdisk`. Put the bootloader, raw kernel and output paths in
`/home/cupiddisk.job`, one per line.

```text
/home/boot.bin
/home/kernel.bin
/home/disk-prefix.img
```

Run `exec /disk/cupdisk`. The result contains the boot and kernel blocks,
both FAT16 tables and the empty root directory for a fresh 200 MiB disk.

On Linux or WSL, `make -C bootstrap/guest check-guest-disk` compares the
prefix with the checked host tool and checks rejected jobs.
`python3 bootstrap/guest/check_guest_disk_runtime.py` runs the job in
Cupid OS, compares the prefix, extends the file with zeroes and boots it.
The replay accepts `--boot` and `--kernel` to select saved guest artifacts.

### Save a complete disk image

Use a HomeFS output path and add the disk size in MiB as a fourth line.

```text
/home/boot.bin
/home/kernel.bin
/home/cupidos.img
image 32
```

For the installed project's kernel job, put `image 32` after any
`root` and `output` lines and before the object list. CupidBuild
writes `cupidos.img` in the output directory. The image keeps the FAT16
partition at sector 20,480. The working
disk needs space for the completed image and any prior copy while HomeFS
publishes the replacement.

To fill the FAT16 data area, add `stage /home/disk-assets` immediately after
`image 32`. The manifest lists an absolute VFS source and an absolute path
inside the new image for each file, one path per line.

```text
/disk/hello.iso
/hello.iso
/disk/wads/freedo~1.wad
/wads/freedo~1.wad
```

In a local CupidBuild plan, `stage disk-assets` reads the manifest from
the project directory. A source such as `media/hello.iso` also resolves
from there. Paths inside the new image still start with `/`.

Choose a size with room for every asset. CupidBuild creates directories as
needed and writes both FAT tables before publishing the image. A failed
stage leaves the preceding image in place.

On Linux or WSL, the replay compares the entire saved disk and boots the
extracted bytes without extending them.

```sh
make -C bootstrap/guest guest-disk guest-build
python3 bootstrap/guest/check_guest_disk_runtime.py --image-mib 32
python3 bootstrap/guest/check_guest_disk_runtime.py --image-mib 200 --stage-iso \
  --stage-wad third_party/freedoom/0.13.0/freedoom1.wad
python3 bootstrap/guest/check_guest_source_plan.py --installed-tree --link-only \
  --image-mib 200 --stage-iso
```

HomeFS can represent a file as a populated prefix and an implicit zero
tail. The disk worker uses this when it extends a new image. File sizes
and reads still describe the full image. HomeFS uses version 1 for a
container of dense files. Version 2 adds a 32-bit little-endian stored
length after each record header. The name and stored bytes follow it.
The current kernel reads both versions.

The 200 MiB replay reopens the working disk, checks its image after a
failed staging request, and boots the extracted bytes. To check large
restores and invalid containers, build the OS and run
`python3 bootstrap/guest/check_guest_homefs_restore.py`.

Run the full boot-media replay from a completed checked Linux or WSL build.

```sh
make -C bootstrap/guest all guest-build guest-compiler guest-linker \
  guest-object guest-raw guest-assembler guest-install
python3 bootstrap/guest/check_guest_kernel_link.py --rebuild-all \
  --production-root /path/to/checked/build
```

The replay requires every ordered pass-one object. Use
`--use-profile-objects DIRECTORY` to reuse a capture. The replay compares
and snapshots each captured object before staging. The guest build plan
then produces both links and the bootable disk prefix.

The raw assembly worker builds the bootloader and validates its ranges and
control edges with CupidDis. The disk job uses the saved bootloader and raw
kernel. The test zero-extends the saved prefix
and boots it with four virtual CPUs. It checks SMP, TLS, e1000 and DHCP,
then runs the shell's `ls` through CupidC.

## Build a bootable kernel from source in one guest plan

Start from a checked Linux or WSL build with its ordinary artifacts.

```sh
make -C bootstrap/guest guest-media-build
python3 bootstrap/guest/check_guest_source_plan.py --production-root /path/to/checked/build
```

The script reads Make's recipes and publishes three read-only ISOs. The
kernel sources, bootloader, linker script, and generated-code headers
are on `/src`. Doom has its own mount at `/src/kernel/doom`. The plan ISO
contains requests under `/plan/jobs` and assets under `/plan/assets`.
HomeFS starts fresh and holds outputs created by the guest.

Build the HomeFS worker to try an editable project:

```sh
make -C bootstrap/guest guest-build
python3 bootstrap/guest/check_guest_source_plan.py --production-root /path/to/checked/build --installed-tree --temporary-objects
```

The checker stages the project, plan and jobs in `/home/project`. It
enters that directory and runs the worker. The plan creates `build`.
Compile lists use `root .` and keep their logical source and include paths.
The kernel job uses the same root to find the bootloader, linker script
and symbol headers. Its `output build` line selects the products directory.
See [ADR 0504](../adr/0504-build-from-an-installed-guest-source-tree.md),
[ADR 0506](../adr/0506-keep-guest-kernel-products-in-the-project.md),
[ADR 0507](../adr/0507-create-output-directories-from-guest-plans.md)
and [ADR 0508](../adr/0508-resolve-build-job-directories-from-the-project.md).

CupidBuild runs the source and asset lists in order. Each list shares
compiler options or an asset wrapping mode. The 430-object plan now uses
19 requests, so the assets fit on the plan ISO. See
[ADR 0503](../adr/0503-run-guest-object-lists-with-shared-settings.md).

Expanding the lists reproduced all 434 earlier steps before the kernel
job and the same link order in both storage modes. Windows and WSL built
identical workers. The Linux checks cover malformed lists, reserved
output names, and a missing input after an earlier successful item.
The first fixture left a temporary candidate behind from a rejection
check. It now removes that candidate before testing the next list.

The final `kernel` job supplies the pass-one objects in link order.
Guest CupidBuild assembles the bootloader, runs both links and symbol
generation, then writes the raw kernel and disk prefix. The host supplies
the object order once. See [ADR 0502](../adr/0502-run-the-kernel-build-sequence-in-guest-cupidbuild.md).

Add `--link-only` to stage checked objects and test the kernel job without
recompiling them. The checker first replays the pass-one link on the host
to catch stale objects before boot. It then compares the seven guest
outputs and boots the new disk with four CPUs.

The first Linux contract caught an uninitialized syscall table in the kernel
job module. Each worker now initializes its own table before using it. The
first link-only fixture omitted two Browser objects, which the image stager
skipped. The checker now reports missing objects before creating media.
The next fixture carried a stale `18NET.CTXT` object. Rebuilding that
asset restored both checked link hashes.

The single-job replay staged all 430 checked pass-one objects. All seven
guest outputs matched, including the 10,697,216-byte disk prefix recorded
below. The resulting disk booted with four CPUs and passed TLS, e1000,
DHCP and `ls`. Windows and WSL built byte-identical workers. The Linux
contract checks malformed object lists and a failed bootloader step, along
with the existing editable and read-only plans.

The replay uses one virtual CPU and retries once if a setup command finishes
without its mount marker. One `exec /disk/b` compiles and assembles the
kernel and Doom, wraps assets, generates the
installation tables, links both kernels, generates and compiles the kernel
symbol table, flattens the kernel, and writes a fresh disk prefix. See
[ADR 0501](../adr/0501-run-guest-build-plans-from-read-only-media.md).

The focused media replay starts with fresh HomeFS and mounts the source
and plan ISOs. The ISR object, generated demo source and object, `hello`
object and executable, and three wrapped assets match the hosted build.
The guest links `hello` from its RAMFS object and runs the executable.

A second media replay staged the 430 checked pass-one objects on FAT16
and ran the final seven steps from `/plan`. The bootloader, both ELFs,
symbol source and object, raw kernel, and disk prefix matched the checked
build. The 10,697,216-byte prefix had SHA-256
`a46676434647dfdc79e6e2f387f4c6b5a9fb42e04c29a0baa9ff644ef63251be`.
The resulting disk booted with four CPUs and passed TLS, e1000, DHCP,
and `ls`.

The complete three-mount replay staged 767 source files. Its 19 requests
rebuilt all 430 pass-one objects in RAMFS and generated and compiled the
symbol object. All eleven saved products matched the checked build,
including the same disk prefix. A four-CPU boot passed SMP, TLS, e1000,
DHCP and `ls`. The earlier four-mount replay produced the same eleven
products.

The editable HomeFS replay also compiled all 430 pass-one objects into
RAMFS from the installed sources. It saved eleven matching products in
`/home`, the output path used by that replay. The resulting disk passed
the four-CPU boot, including SMP, TLS, e1000, DHCP and `ls`.

The default mode keeps every object in HomeFS. In the earlier HomeFS plan
replay, all 428 pass-one objects, the generated symbol object, three
installation sources, the trampoline, and the final boot and kernel
products matched the checked build. The 10,697,216-byte prefix had SHA-256
`7611f033ac4caa9f10852461ec2f0d1321e17d10cbcde40383679f27870d3d6f`
in that run.
The host extends that prefix with zeroes to 200 MiB. A fresh four-CPU
boot passed the SMP, TLS, e1000 and DHCP checks and ran `ls`.

Use `--temporary-objects` to keep the pass-one objects in RAMFS. The
checker compared the saved installation sources, trampoline, and final
products with the checked build in this mode. The 10,697,216-byte prefix
had SHA-256 `dc6df4f3767363581ba7674bc2c95d7b8921aeed9f5b8ccb37a23a2fbf43b742`.
It booted with four CPUs and ran `ls`. The intermediate objects disappear
at shutdown. Preparing the source media and build plan still uses Linux
or WSL.

## Prepare kernel requests in CupidBuild

`project-kernel` reads the installed checkout's checked
`bootstrap/guest/kernel.layout`. The layout records the installation
lists, compiler options, source roles, and pass-one link order. It has
431 object records. CupidBuild makes an in-memory request for each worker
or batch, creates `build`, and calls the existing two-link kernel job.
Source paths inside the compiler keep their checkout-relative spelling.

Set up the checked guest driver and two project job files as described in
[TOOLS.CTXT](../../bootstrap/guest/TOOLS.CTXT). The native replay stages
the source closure, the layout, the settings, and the driver. It computes
the expected outputs independently from the supported host graph.
The release ISO and Freedoom WAD stay on the working FAT16 volume.
The project's stage file points to them under `/disk/release`, so
HomeFS holds the checkout and its products without loading a second
copy of each staging input.

```sh
make -C bootstrap/guest check-guest-build check-project-layout
python3 bootstrap/guest/check_guest_source_plan.py --native-project \
  --installed-tree --temporary-objects --image-mib 200 --stage-iso \
  --stage-wad third_party/freedoom/0.13.0/freedoom1.wad \
  --release-output build/guest-engine/checked-release.img
python3 bootstrap/guest/check_guest_release_runtime.py \
  build/guest-engine/checked-release.img
```

The replay saves the read-back image after the hosted byte comparison and
four-CPU boot pass. It writes the file beside the previous image before
replacing it. The runtime check boots private copies to run `ls`, mount
the ISO, copy and read its text fixture, edit a HomeFS file in Notepad,
and run the Freedoom timedemo. The Doom check uses the default WAD search
and requires the staged Freedoom path, all 7,117 game ticks in `demo1`,
and a return to the shell. To run one check, use `--programs-only`,
`--notepad-only`, or `--doom-only`. `--logs` selects a serial transcript directory.
`--key-pause` adjusts the time between emulated USB key reports.
The 200 MiB release built with the streaming HomeFS writer completed
all 7,117 game ticks and returned to the shell on WSL. The
[Freedoom runtime record](FREEDOOM-RUNTIME.md#streaming-kernel-release)
has the image identity and command results.

The export tests preserve an existing image when boot or file writeback
fails. A successful export keeps the compared bytes. A 200 MiB link-only
run with both input assets in HomeFS reached the disk job and failed when
HomeFS tried to allocate 99,111,435 bytes for its container. Moving the
input payloads to FAT16 lowered the failed allocation to 70,254,841 bytes.
The staging test verifies that the checkout snapshot carries the
manifest paths and leaves the asset payloads on the working disk.

The shell and ISO checks passed on Windows and WSL using the 200 MiB
image that matched the guest disk job. Both ran `ls` and `cat` and copied
the same 22-byte ISO fixture into HomeFS. The image SHA-256 was
`abdba24f148cdbb528a25c240314806dd3c326e2f9430a67b9398d0e7cb39f8a`.
The first smoke attempt used shell redirection, which the key injector
could not type. The revised check copies the ISO file in the guest and
compares the bytes saved by HomeFS after the guest shuts down.
A separate four-CPU smoke opened the Notepad window on Windows and WSL
after mounting the same ISO. The edit-and-save check copies the fixture
to HomeFS, opens that copy, waits for the Notepad window, and sends the
edit and save keys. It compares the saved file after closing QEMU. On
both hosts the edit saved the same 13 bytes with SHA-256
`17d6ffb21ae29c2f3940afe4c387f535255e52c041d545ae67ad3ad8d53c2f11`.
The runtime tests reject a stale window marker and an unchanged file.
An earlier runner sent Ctrl+Q immediately after Ctrl+S. Both hosts logged
the save and waited for a window close that never arrived. The runner
now waits for the save to reach HomeFS and checks the file on disk.
The shell, ISO, and automated Notepad checks passed on both hosts using
the later streaming HomeFS image. Windows passed with `--key-pause 1.2`.
The WSL Notepad run at that spacing missed the ISO mount. It passed with
`--key-pause 1.8`. All 158 release and terminal tests passed on each host.

Run `python3 bootstrap/guest/check_guest_source_plan.py --write-project-layout`
after changing the supported kernel build inputs and review the result.
`check-project-layout` compares the checked layout with the current Make
object order, installation recipes, asset jobs, and compiler profiles.

The Linux syscall fixture built a kernel with compiler options from the layout,
a text asset, and an ELF assembly object. HomeFS and RAMFS intermediates
produced matching objects, links, and disk prefixes. The fixture also
compares the complete 32 MiB image with a checked FAT16 layout and a
staged text file. The fixture rejects
unknown roles, repeated paths, traversal, unsupported versions, oversized
lists, invalid image settings, and project-only requests on read-only
media. A failed compile keeps the existing kernel and disk output.

A four-CPU boot ran the project job from HomeFS and published a staged
32 MiB image. All seven saved products matched the Linux fixture. The
image SHA-256 was
`d3aaef0e7005e9647009a6e0411c5ee8924dab37d1fd4abeea7d8121e986d020`.
The checked Windows and WSL hosted compilers produced identical bytes
for both changed CupidBuild objects. The source ISO check read back
67 files and seven directories.

The first fixture run found that the project worker needed its own syscall
table initialization before it called the `cupid.h` string functions.
The disk check also accounts for the partition table that CupidObj writes
over the boot sector's reserved bytes.

The original full `project-kernel` replay rebuilt all 431 objects from
804 installed inputs. Independent HomeFS readback found ten products that
matched their host references byte for byte, including both kernel links,
the raw kernel, the bootloader, the generated symbols, the three installation
sources, and the SMP trampoline. The disk worker returned `input` while
preparing the complete image. In that replay, the ISO and WAD still lived
in HomeFS and the saved container held 73,137,519 bytes. The failure
happened after both links and left no release image.

## Rebuild the guest tools from the work disk

In the guest terminal, build the six tools from the editable checkout.

```text
cd /home/project/bootstrap/guest/selfhost
exec /disk/b
```

The plan compiles 29 objects once and links CupidC, CupidASM, CupidDis,
CupidLD, CupidObj and CupidBuild under `selfhost/build`. Run a user build
with the CupidBuild you just compiled.

```text
cd /home/project/user
exec /home/project/bootstrap/guest/selfhost/build/cupidbuild.elf
exec /home/project/user/build/hello.elf
```

To inspect that executable, create `/home/cupiddis.job` with these lines.

```text
/home/project/user/build/hello.elf
/home/hello-disassembly.txt
```

Run `exec build/cupiddis.elf` from `/home/project/bootstrap/guest/selfhost`
and open the report in Notepad. An optional third line selects `elf32`,
`pe32`, `raw16` or `raw32`. The default is ELF32. A CupidBuild plan can
run the same job with a `disassemble` step. The worker writes the report
under `/home` or `/tmp` and preserves previous output on failure.

To check the project against a completed host OS build, prepare the
reference files and run the two-generation QEMU check.

```sh
make -C user all
make -C bootstrap/guest guest-compiler guest-assembler guest-disassembler guest-linker guest-object guest-build
python3 bootstrap/guest/check_guest_toolchain_project.py
```

When a compiler change alters the user objects, build `cat`, `hello` and
`ls` with the matching hosted compiler. Pass their directory to the check
with `--user-build`. It reads the three executables and their `.o` files
from that directory.

You can run the two generations separately to keep a checkpoint. The
first run saves its HomeFS after comparing the sources and all 35 products.
The second checks those bytes again, then starts the rebuilt CupidBuild
and checks the new tools and user programs.

```sh
python3 bootstrap/guest/check_guest_toolchain_project.py \
    --save-first-generation-snapshot build/guest-generation-one.sys
python3 bootstrap/guest/check_guest_toolchain_project.py \
    --first-generation-snapshot build/guest-generation-one.sys
```

On Linux or WSL, `make -C bootstrap/guest check-guest-build` also builds
the native worker contract. Pass `--native` to the project check to
compare its objects and tools and test malformed requests.

Before standalone CupidDis joined the plan, the four-CPU check saved
both guest generations. All 28 shared objects,
five executable pairs, four tool behavior outputs and six user build
products matched their host references. A bad assembly request left the
previous good object intact. The rebuilt CupidBuild ran the user build,
and `hello.elf` printed its message and returned to Terminal.

The rebuilt CupidBuild is 3,401,064 bytes with SHA-256
`e84c0642d80558efb2c5efb2f996f7cbe432009d4e0921903ec6891315b00e9d`.

To build the OS with that worker, change to `/home/project` and run
`exec /home/project/bootstrap/guest/selfhost/build/cupidbuild.elf`.
The kernel plan writes `/home/project/build/cupidos.img`.

The following host check starts with a fresh 384 MiB work disk, builds
the tools, and runs the new CupidBuild on the installed kernel project.
It compares the saved worker and release products with the host build,
boots the resulting disk on four CPUs, then saves the checked image.

```sh
python3 bootstrap/guest/check_guest_source_plan.py --rebuild-worker \
  --temporary-objects --image-mib 200 --stage-iso --timeout 28800 \
  --stage-wad third_party/freedoom/0.13.0/freedoom1.wad \
  --release-output build/guest-engine/rebuilt-worker-release.img
```

The rebuilt worker produced a 200 MiB release with SHA-256
`bb64c4c072be3c7887b24b43c8bc97f89452de27f3fdaa64d924839ef66708e2`.
All eleven release products matched, down to the generated symbol table.
PID 4 loaded the rebuilt worker, published the disk and released its
compiler image lease at exit. The exported disk booted on four CPUs and
passed the Terminal smoke.

## Keep a bootable source work disk

If you have a working disk, [build from Terminal](GUEST-BUILDS.md).
You can check one source file without rebuilding the entire OS.

Prepare the work disk from a checkout on Windows, Linux or WSL. The
command checks the editable source inventory, refreshes the staged
inputs in `build/seed` and reads the kernel and worker there. It puts
the editable sources and build plans in HomeFS and the worker and
release assets on FAT16. It creates the output directory if needed.

Under `/home/project`, you can browse and edit the kernel, drivers,
bundled programs, Doom and the Cupid toolchain. The checkout includes
the Linux and Windows tool sources alongside the guest tool sources.
`bootstrap/guest/workdisk/source-files.lst` records the source files
copied from the host, and the guest's `files.lst` carries them into the
next work disk.

```sh
make -j4 all
make -j4 -C bootstrap/guest guest-build
python3 bootstrap/guest/check_guest_source_plan.py --temporary-objects \
  --stage-iso --stage-wad third_party/freedoom/0.13.0/freedoom1.wad \
  --prepare-work-disk build/guest-engine/checkout.img
```

In PowerShell, use `python` and enter the preparation command on one
line. The disk writer uses the checked Windows seed on that host.
If the WAD is a Git LFS pointer, run `git lfs pull` before preparing the disk.
When using `--production-root`, run both Make commands in that checkout.
The source files, kernel and guest CupidBuild come from the selected root.
After adding or removing a tracked source, run
`python3 bootstrap/guest/check_guest_source_plan.py --write-checkout-inventory`
and commit the updated inventory. Source exports can use the saved list.

The work disk is 384 MiB so FAT16 has room for both HomeFS snapshots
while it saves a new build. The release defaults to 200 MiB. Set
`--image-mib` to change the size of the release written by CupidBuild.
Before replacing an existing disk, the preparation command reads back
HomeFS, the worker at `/b` and every requested release asset.

Boot the work disk directly in QEMU.

```sh
qemu-system-i386 -m 512M -boot c \
  -drive file=build/guest-engine/checkout.img,format=raw,if=ide \
  -device piix3-usb-uhci -device usb-ehci -device usb-kbd -device usb-mouse \
  -serial stdio
```

In the Cupid OS terminal, run these commands.

```text
cd /home/project
exec /disk/b
```

Keep booting the same work disk to edit the checkout and build again.
The produced release is `/home/project/build/cupidos.img` inside it.
To build the user programs, run the following in the guest terminal.

```text
cd /home/project/user
exec /disk/b
exec /home/project/user/build/hello.elf
```

The user plan compiles the three files under `examples` and links
`cat.elf`, `hello.elf` and `ls.elf` under `user/build`. The compiler
reads the local `cupid.h`. Edit any example and run the plan again.
Wait for CupidBuild and HomeFS to finish saving before closing QEMU.
The release checker can still verify a fresh checkout against the host
build and export the exact release separately.

An independent readback of the original kernel work disk matched 808 files, including
all 804 checkout inputs and the layout and job files. The 13,534,446-byte
HomeFS snapshot loaded in a four-CPU WSL boot, which entered the checkout
and ran `ls`. The pristine work disk SHA-256 is
`bf2a2ebde12a26ef17fdbb2194e347022c7704efa4ba18d4fc76df465a96aa4a`.
All 98 focused tests passed on Windows and WSL.

The editor work disk also passed a readback of all 866 HomeFS entries.
A private four-CPU boot rebuilt the user programs and ran the new
`hello.elf`. The 384 MiB source image kept SHA-256
`b0c50c84a555f23366e46090aa2c37877ee6a994d75cad041e9c144791ced050`.

## Export a file from a stopped work disk

After building in Terminal, shut down the VM. Copy the saved release to
the host with the following command.

```sh
python3 bootstrap/guest/export_guest_file.py build/guest-engine/checkout.img \
  /home/project/build/cupidos.img build/guest-engine/release.img
```

The same command accepts other saved files under `/home`. It reads the
work disk without changing it, checks the HomeFS records and restores
the zero-filled tail of a sparse file. It replaces the destination
after the new file has been written and synced.

## Publish the next source work disk inside Cupid OS

Build the six tools in `/home/project/bootstrap/guest/selfhost` and the
kernel in `/home/project` first. Save your edits. If you built a release,
export it from the stopped work disk before publishing the next checkout.

```sh
python3 bootstrap/guest/export_guest_file.py build/guest-engine/checkout.img \
  /home/project/build/cupidos.img build/guest-engine/release.img
```

After verifying the export, reopen the working disk and run
`rm /home/project/build/cupidos.img` in Terminal. This frees the release's
HomeFS memory for publication. Then run these commands.

```text
cd /home/project/bootstrap/guest/workdisk
exec ../selfhost/build/cupidbuild.elf
exec build/checkout.elf
```

When the archiver reports `[checkout] wrote /home/project/build/checkout.sys`,
publish the disk.

```text
cd publish
exec ../../selfhost/build/cupidbuild.elf
```

The result is `/home/project/build/work.img`. Its bootloader and kernel
come from the guest kernel build. Its `/disk/b` is the rebuilt CupidBuild.
It carries the listed sources, their build plans and the same release
assets as the running work disk.

The archiver reads `bootstrap/guest/workdisk/files.lst`. Each line names
one file relative to `/home/project`. Edits to listed files go into the
next checkout. Add a line for a new source or header you want to carry.
Keep each path unique and terminate the last line with LF. A missing
source or failed write preserves the previous archive.

Shut down the VM, then export the new work disk on the host.

```sh
python3 bootstrap/guest/export_guest_file.py build/guest-engine/checkout.img \
  /home/project/build/work.img build/guest-engine/next.img
```

To repeat the publication check, build the reference archiver and pass
the prepared source disk to the checker. It stages known bootloader,
kernel and worker products, edits a source file in the guest and checks
the new archive and disk before booting a private copy.

```sh
make -C bootstrap/guest guest-checkout
python3 bootstrap/guest/check_guest_checkout.py --source-disk build/guest-engine/checkout.img
```

To test a full rebuild, start from a freshly prepared work disk. This
check copies it and builds all six tools with the seed. It saves
`rebuilt-cupidbuild.elf` and compares it with `/b` before starting the
kernel build. A worker mismatch stops the check and prints both hashes.
The new CupidBuild builds the kernel, release, archiver and next work
disk. Each phase boots the same working copy. The check keeps the release as
`release.img` before removing its copy from HomeFS. It exports the published
work disk as `next.img`, compares every byte with the starting disk, then
boots it and runs the user build and `hello.elf`. Allow several hours for
emulation. The checker gives each command four hours by default. Increase
`--timeout` on a slower host.
Pass `--reference-release cupidos.img` to compare the exported release
with a hosted build made from the same checkout and release assets.
The checker waits 0.85 seconds between keys. If the guest drops a
character, retry with `--key-pause 2.2`. Each boot reports time to the
terminal, time spent typing and the wait after Enter. Linux also reports
QEMU's peak resident memory when available. HomeFS save counts and bytes
written cover the whole serial log, including startup. The checker times disk
copies, exports and comparisons separately. It reads both images again
on every retry, even if the file sizes and timestamps match.

```sh
python3 bootstrap/guest/check_guest_checkout.py --fixed-point build/guest-engine/checkout.img \
  --work-directory build/guest-engine/work-disk-check --timeout 43200
```

The December 2 replay rebuilt the five guest tools, the kernel and the
200 MiB release. The rebuilt CupidBuild then built the source archiver
and published the next disk. Host readback compared all 402,653,184
bytes with the starting disk. Both had SHA-256
`ebc664ae2f68bc9de3391d87a0c4a300b6c9ea519c79271a9ccecc535a5532ad`.
The exported disk booted with four emulated CPUs. Its rebuilt CupidBuild
saved three user objects and three executables. The loader ran `hello.elf`,
then released its executable region when the program exited.

The publication phase needed a retry after the emulated keyboard
dropped a character in the worker path. The retry reused the saved
tools and kernel after checking their bytes. Running the worker with
a shorter relative path avoided the failed command.

## Stream HomeFS saves to the working disk

The FAT16 input move reduced the failing 200 MiB release save from a
99,111,435-byte allocation to 70,254,841 bytes. An allocator-limited
fixture reproduced the same error with 20,552 bytes of HomeFS records.
It returned `-28` before the writer ran. The same records saved when
the allocator allowed the whole buffer.

HomeFS now sizes a snapshot and gives the reserved FAT16 writer a
reader for its records and file bytes. FAT16 fills one sector at a
time and keeps the old chain until the new directory entry is durable.
The storage guard keeps the tree stable and the owning process alive
through the write and any rollback. Recursive sync skips the in-flight
snapshot. An earlier version dropped the guard while FAT16 pulled the
snapshot. The scheduler could then terminate the owner mid-save.

The native contract sets a 256-byte allocation limit and compares the
complete version 1 and version 2 snapshots with expected bytes.
It checks the sparse logical size, nested parent order, a failed
writer and successful retry, invalid file lengths, and a recursive
sync while the save holds the storage guard. Checked CupidC compiled
the changed kernel sources on Windows and WSL.

The checked kernel recipe initially rejected a new direct lock-header
dependency because its source capture was fixed. The implementation
uses the existing block cache's storage guard, which owns both the
cache lock and the HomeFS sync call.

CupidBuild rebuilt the kernel and accepted all 16 exact artifact sizes.
Windows and WSL produced matching HomeFS, FAT16, block-cache, and dglibc
objects. The raw kernel is 9,514,996 bytes with SHA-256
`1eae0d5d38f41bf16a14b79fe4acafbbdaa830a58f1ae59ed7acee3f299231c1`.

A clean native Windows build and the WSL build matched all 432 kernel
objects, the generated symbol source, the bootloader, both ELF links,
and the raw kernel. Both normal 200 MiB images had SHA-256
`358b65140e3309e35330804f6f60958c2910d49da57a4d4611e1dbdc0c415447`
before boot. Both booted on four CPUs and ran `ls` through CupidC.

The first four-CPU storage run passed the HomeFS config and save checks.
The older RamFS diagnostic then failed because it expected 64 KiB.
The diagnostic now reads the filesystem's 1 MiB limit from `ramfs.h`
and checks the last byte, the first rejected write and seek, and the
saved file size. The corrected four-CPU run passed the full dglibc
diagnostic, including the FAT16 and HomeFS checks.

The link-only replay with the streaming kernel and both inputs on FAT16
saved a 70,257,293-byte HomeFS container. All seven boot, link, symbol,
and disk products matched the hosted references. The complete image
contains the checked ISO and Freedoom WAD at their release paths. QEMU
booted the exact 209,715,200-byte image on four CPUs and ran `ls` before
the check exported it. Image SHA-256
`3225e46719d673c691039764d3e41cad3510a7ffea943f37f0ca12e52c87f824`.

## Store large HomeFS files in blocks

The replay with the streaming kernel rebuilt all 431 objects from 804
inputs. The saved HomeFS tree held all ten non-disk products, each matching
the host reference. The disk worker reached WAD staging and logged
`kmalloc(67108864) failed` while growing its 32 MiB buffer. It removed
its pending file and saved the 44,287,403-byte checkout and build tree.

HomeFS now grows large file data in 64 KiB blocks. The same block walker
serves normal reads, FAT imports, restores, and snapshot publication.
The native fixture writes across block boundaries, restores the exact
sparse records, and rejects allocation and FAT read failures while
preserving the previous file or tree. The fixture caps data allocations
at 64 KiB and snapshot allocations at 256 bytes.

Windows and WSL compiled the same 42,884-byte HomeFS object. CupidC,
CupidLD, and CupidObj rebuilt the kernel. The raw kernel measures
9,517,472 bytes with SHA-256
`5ad0ef71d384d5a74f3fc980b792e668e5fe994b178ae3e80113c266f9796cb5`.

The corrected kernel reran the disk job with the saved checkout, kernel
products, and FAT16 assets. HomeFS saved 83,848,874 bytes. The new disk
matched all 209,715,200 bytes of the earlier link-only reference with
the ISO and WAD. The worker test used a job staged before boot after the
terminal missed the setup copy. Its direct `exec` lacked the JIT marker
required by the smoke wrapper. A separate four-CPU boot of the extracted
image completed `ls` through CupidC and passed the strict runtime check.

The normal Windows and WSL builds passed all sixteen artifact size checks
and produced the same 200 MiB disk, SHA-256
`4bab8f6a5b394239b35a38abb06388756d185ca59dc010cb5bc6642c6767683a`.
Both booted on four CPUs and ran `ls`. A second WSL boot passed
`dglibc_test`, including the RamFS limit, busy FAT16 replacement, and the
HomeFS mount, depth, and batch boundaries. The checked source ISO matched
all 67 files and seven directories. The project layout matched Make.

## Full installed-tree release

A fresh `project-kernel` run with block-backed HomeFS rebuilt all 431
pass-one objects from 804 checkout files and saved an 83,862,292-byte
HomeFS container. The shell ran CupidBuild from the installed tree and
reported completion. Independent readback matched all eleven products,
including both kernel links and the 209,715,200-byte release with the
checked ISO and Freedoom WAD. Release SHA-256
`bb64c4c072be3c7887b24b43c8bc97f89452de27f3fdaa64d924839ef66708e2`.

The replay booted the exact image on four CPUs and ran `ls` before
exporting it. Private four-CPU boots on Windows and WSL passed the shell,
ISO, and Notepad checks. HomeFS readback matched the 22-byte ISO fixture
and the 13-byte edit on both hosts. A Windows run at 1.8 seconds between
keys saved a file with an unexpected length. The first retry missed the
editor launch. The same command at 2.4 seconds saved the exact edit. The
exported disk kept the digest above.

Byte-identical reconstructions finished all 7,117 ticks of Freedoom's
`demo1` and returned to the shell on four CPUs under Windows and WSL.
[Disk identity and timing](FREEDOOM-RUNTIME.md#full-installed-tree-release-2026-12-02)

## Notepad release check

This command exercises the installed editor on the compiler source.

```sh
python3 bootstrap/guest/check_guest_release_runtime.py cupidos.img \
  --notepad-source toolchain/cupidc_frontend.cc --key-pause 2.4
```

The check opens a private copy, replaces its contents, undoes the edit,
types `x` and saves. It compares every saved byte against `x` followed
by the source. It also checks a rejected save, a binary file, the
clipboard limit, and edits across CRLF and LF lines.

Ubuntu 24.04 and QEMU 8.2.2 booted the matching normal build on four CPUs.
The shell and ISO checks passed. The first Notepad run mounted the ISO,
then timed out waiting for the setup copy to finish. The check now stages
its text fixture and a CupidC launcher on a private FAT16 copy. The
launcher checks the number of bytes copied into HomeFS, then opens the
file in Notepad. The checker still types the edit and reads the saved
bytes independently. The shell check still mounts and reads the ISO.
With 1.8 seconds between keys, both Windows and WSL passed this launcher
check on the guest-built 200 MiB release and read back all 13 expected
bytes. The 97 focused tests passed on each host.

## Retained proof

The module SHA-256 is
`732dabe3f2086109c85661b9aa4c648188bee70dcc746bcb4e80bd62b658b9bd`.
Independent readback rechecks all 114 inputs, both sets of objects, both complete
modules, ELF segment bounds, executable entry and the absence of unresolved
symbols. It also checks every execution result and exported payload.

The [archive](evidence/freestanding-engine-proof-20261110.json.gz) contains
153 file records and 143 payloads, including the experimental API, harness,
controllers, failures, sources and built products. It has 2,470,024 bytes and
SHA-256 `64f59ff10000ea54c4202af9384795597a6fbb816fc74d81df275ae04f9ab34b`.

The [guarded-stack archive](evidence/freestanding-engine-stack-proof-20261110.json.gz)
adds 133 file records, nine payloads and 124 verified references to the first
archive. It retains the two rejected stack sizes, complete nine-source run,
harness, trampoline and independent object/module comparisons. Its 59,167 bytes
have SHA-256
`e81891394f0882aef3d28b34d9df10c9ce3909e9d5a395b64d01a7e5bee6b93a`.
