# Toolchain bootstrap

## Current production checkpoint

GNU Make starts the checked Cupid tools. They compile, assemble, link
and publish the OS disk and user programs. To rebuild those tools,
CupidBuild checks all twelve seed binaries and hashes 144 source files.
Each generation builds the next. Stages three and four must match byte
for byte, including the startup objects.

For the Linux SDK, stage four builds the first worker. The worker reads
the checkout, builds both sets of contracts and checks the i386 runtime.
CupidBuild then checks the manifest and installs 22 executables. Windows
uses WSL to build the SDK and native CupidBuild to install it.
Both host verifiers read 53 object comparisons and 16 program comparisons.
The CupidC object test links 34 modules with its driver. CupidDis links
its driver with separate raw instruction and image tests.

See [CupidBuild](CupidBuild) for commands and [Getting Started](Getting-Started)
for host setup. Python runs the independent checks, including the build
graph audit below.

Hosted toolchain rebuilds have reached a fixed point on Linux and Windows.
A fixed point means two consecutive stages produce identical checked objects
and tools. Both installed CupidC seeds omit unused internal inline
functions, which cuts the three example programs' i386 code by 74 percent.
The seeds come from the same 144-file source snapshot and pass the i386
checks for unions by value and records passed through variadic calls.
Cold builds on Windows and WSL produced the same disk image and example
programs. The checked compiler forwards fixed cdecl callbacks through
table members and packs short cdecl argument lists. It emits 1,765
code bytes for the three example programs.
[Bootstrap records](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/README.md)

## Rebuild from checked seeds

Run from the repository root.

| Check | Linux or WSL | Native Windows |
| --- | --- | --- |
| Verify the checked seed | `make verify-bootstrap-seed` | `make verify-windows-bootstrap-seed` |
| Rebuild the hosted toolchain | `make bootstrap-from-seed` | `make bootstrap-windows-from-seed` |
| Check the active build graph | `make check-bootstrap-audit` | `make check-bootstrap-audit` |

The [ownership audit](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/ACTIVE-SOURCE-AUDIT.md)
shows which tool produces each part of the current build.

When changing an SDK contract, run `make check-bootstrap-audit` from the
checkout. It compares the worker's sources, compile time limits, output
names and link order with the publisher's plans.

`make sync-demos` and `make sync-user` call `image --existing-image` in
the checked CupidBuild. The command stages the files on FAT16, keeps the
boot and kernel bytes and replaces the image after the full write passes.

## Prepare a kernel build inside Cupid OS

[Rebuild Cupid OS](Rebuild-Cupid-OS) gives the Terminal commands to
compile one kernel file, assemble and inspect a module, build a release
or rebuild all six tools.

The guest CupidBuild driver can prepare the kernel requests from the
checkout's source layout. The layout includes the compiler profiles,
installation inputs, asset roles, and pass-one link order.
[CupidBuild](CupidBuild#build-a-kernel-from-an-installed-checkout) shows
the job files and the terminal command.

The installed-tree replay used `project-kernel` to rebuild 431 pass-one
objects from 804 checkout files. All eleven products matched the host
build, including the 200 MiB disk with `hello.iso` and Freedoom. That
disk booted on four CPUs and passed the shell, ISO, and Notepad checks
on Windows and WSL. [Replay and results](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#full-installed-tree-release)

FAT16 keeps checkpoints for backward seeks through the Freedoom WAD.
Freedoom supports USB and PS/2 mice, including clicks between game updates.
The PCM decoder was checked against every sound effect in the bundled IWAD.
Doom renders MIDI notes due at the same clock time in the same audio slice.
OPL3 skips rate calculation for voices that have fully released.
Tempo changes apply to queued notes in every track.
Use `doom -nomouse` to disable mouse input.
The release checker can run the Freedoom timedemo, capture AC97 playback,
or check a menu save and reload across two boots with e1000 or RTL8139.
[Freedoom runtime checks](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREEDOOM-RUNTIME.md)

The guest corpus compiles the embedded CupidC programs. It runs the float,
SIMD and inline CupidASM demos in both JIT and saved ELF form. Both modes
run the full double demo, including its REPL calls. A dedicated ELF
checks floating-point pointer and record updates.
Shell `cc` and `ccc` use eight bytes for `long long`, `I64` and `U64`.
The corpus runs the wide-integer demo in both modes. It checks division,
remainder, updates, wide returns and conversions to and from `float`
and `double`. It also checks wide array bounds, enums and switch cases.
Both modes check const pointer stores. The demo calls a const callback
that returns a pointer to const data and updates writable data through
a const pointer.
A separate JIT demo checks nested switches and loop exits.
The large-program check compiles 1,800 functions and 400 methods in
both shell modes and runs the resulting program.
[Corpus check](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/README.md#remaining-checks)

The standalone and hosted compiler pass C structs and unions through fixed
and variadic i386 calls. GNU mode can read them with `va_arg`.
[Record arguments and `va_arg`](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/adr/0526-pass-records-through-i386-variadics.md)

## Freestanding compiler engine

`make -C bootstrap/guest` builds an i386 ELF with the full CupidC compiler
pipeline and no host runtime. On Linux or WSL, the command below loads that
ELF on a two-MiB stack and has it rebuild its nine source files. The check
compares each object and the relinked ELF byte for byte.

```sh
make -j4 -C bootstrap/guest check-linux
```

`make -C bootstrap/guest check-load` runs the ELF checks without replaying
the compiler. `make -C bootstrap/guest source-iso` packages the engine and
its source tree as a read-only ISO that Cupid OS can mount.

`make -C bootstrap/guest guest-compiler` builds the standalone CupidC ELF
with a Cupid OS syscall adapter. On Linux or WSL,
`make -C bootstrap/guest check-guest-compiler` compares the emitted object
and checks rejected requests.

Cupid OS loads the worker into a dedicated arena with a two-MiB stack.
Mount the source ISO at `/src`, place the two-line request in
`/home/cupidc.job` and run `exec /disk/cupcc` after staging the executable
as `/cupcc` on the guest disk. The first QEMU run rebuilt `ctool.o`
byte for byte and released the worker lease. A longer run mounted the
source ISO from HomeFS and rebuilt the complete CupidC frontend. The object
read back from the guest disk matched all 1,024,260 checked host bytes.
[Engine build and evidence](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md)

Compiler jobs can set the include search order, macro definitions, forced
headers and Doom compatibility. The production compiler replay uses the
checked kernel and Doom profiles. A `bundle` job compiles several sources
under one profile and saves their objects in an ISO. The kernel replay
can use those objects in both links.

The user-program replay compiles, links and runs `cat`, `hello` and `ls`
inside Cupid OS. It compares the saved objects and ELFs with the checked
host build. [Replay commands](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#rebuild-and-run-the-user-examples)

## Guest linker

`make -C bootstrap/guest guest-linker` builds the CupidLD worker. Set up
`/home/cupidld.job` with the output path, text base, entry symbol and ordered
object paths, one per line. Stage the ELF as `/cupld` and run
`exec /disk/cupld`. The source ISO includes the job format in
`/src/bootstrap/guest/TOOLS.CTXT`.

The linker supports the fixed addresses for ordinary executables and compiler
workers. A four-vCPU run linked and executed `hello.elf`. The saved ELF
matched the checked host link. The Linux check exercises both base addresses,
script layouts and rejected requests.

For a script layout, put `script` on the second job line and the script path
on the third. The kernel replay uses the production `link.ld` and both
ordered object sets from Make.

Between the links, the guest symbol worker uses CupidDis and CupidObj to
generate the kernel symbol source. CupidC reads it from HomeFS, and the
second link uses the resulting object.

CupidC tracks the highest selector in each initializer list so it can
compile large sequential tables efficiently. Out-of-order selectors keep
their source order and duplicate checks.

CupidASM also reproduced the 2,560-byte production bootloader inside Cupid
OS. CupidDis decoded the result with the generated mixed-mode range map.

The standalone CupidASM worker reproduced the interrupt and context-switch
objects. It checks the object with CupidDis before saving it. The kernel
replay accepts `--rebuild-assembly` to use both guest-built objects.

Cupid OS rebuilt all thirteen standalone compiler objects and linked a new
CupidC executable from them. The guest ELF matched the checked host build
byte for byte. It ran in Cupid OS and reproduced `ctool.o` again.

Cupid OS rebuilt and ran the complete CupidASM, CupidLD, CupidObj and
CupidBuild workers. The assembler includes CupidDis. The linker produced
the checked `hello` ELF, CupidObj wrapped the kernel JPEG, and the rebuilt
driver ran a checked assembly job. The peer replay can also rebuild
CupidC. It reads its build plan from an ISO and starts with a fresh HomeFS.
[Peer replay commands](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#rebuild-and-run-the-peer-workers)

One guest build plan used 19 requests and three read-only ISOs to rebuild
all 431 linked kernel objects, including Doom and the generated symbols.
All eleven saved products matched the checked build. The resulting disk
booted with four CPUs and ran `ls`.
The source-media worker reads jobs and assets from `/plan` and headers
from `/src`. Source lists share compiler options. Asset lists share a
wrapping mode. The production replay uses three read-only mounts.
The installed-tree mode enters `/home/project` and reads `cupidbuild.job`
there. Its job paths can be relative to the project. The compile lists
and kernel job can use `root .`. The plan creates `build` and
saves its persistent products there. A full rebuild from editable sources
matched the same eleven products and booted with four CPUs.
The self-host project also builds a standalone `build/cupiddis.elf`.
Give it `/home/cupiddis.job` with the absolute input and report paths on
separate lines. Add `pe32`, `raw16` or `raw32` on the third line to inspect
those formats. With two lines, it reads ELF32.

Run `make -C bootstrap/guest guest-build` to build the guest CupidBuild
executable with the checked host tools. This step runs without Python.
Run the disk preparation script from the checkout. It reads the kernel
and worker from `build/seed` and installs the worker at `/b` on FAT16.

The editable work disk also includes the hosted Cupid tool sources and
the OS sources outside the build plan under `/home/project`.
The fixed-point check compares the rebuilt CupidBuild with `/b` before
building the kernel. It then compares the complete exported disk and
boots the copy. [Prepare and replay the work disk](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#keep-a-bootable-source-work-disk)

One CupidBuild command also compiles and links `cat`, `hello` and `ls`
from a source ISO. All six files match the hosted build, and each program
runs from HomeFS.
[User example replay](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#rebuild-and-run-the-user-examples)

The source ISO also carries the shared CupidASM, CupidDis and CupidObj
sources and headers. `make -C bootstrap/guest peer-objects` builds the checked
reference objects for comparisons with guest output.

The raw assembly worker builds the bootloader and AP trampoline. CupidDis
checks the instructions and targets before either binary is saved. See the
[raw assembly job format](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#check-raw-boot-assembly-inside-cupid-os).

## Guest CupidObj

`make -C bootstrap/guest guest-object` builds the CupidObj worker. Stage it as
`/cupobj`, place the ELF path and a `/home` output path on separate lines in
`/home/cupidobj.job`, then run `exec /disk/cupobj`.

To wrap an asset, put its input and output paths first. Add `wrap` or
`wrap-text` on the third line and the path from the repository root on the
fourth. CupidObj uses the fourth line to name the data symbols.
Use `wrap-readonly` followed by an explicit symbol stem for `.rodata`.
Use `wrap-jpeg` for sequential JPEG, with a separate stream and ELF check
before publication. `wrap-bundle` built all 183 kernel assets in one job.

The installation worker reads the production file lists and generates the
`bin`, `docs` and `demos` sources in HomeFS for CupidC to compile. See the
[installation job format](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#generate-kernel-installation-sources-inside-cupid-os).

The guest flattener reproduced all 9,507,492 bytes of the checked raw kernel.
Each worker reuses released work buffers and drains the cache before
publishing output and on return.

## Guest disk template

`make -C bootstrap/guest guest-disk` builds the disk-template worker. Put
the bootloader, raw kernel and output paths in `/home/cupiddisk.job`, then
run `exec /disk/cupdisk`. The output covers the standard disk from the boot
sectors through the empty FAT16 directory.

The boot-media replay feeds the guest-built bootloader and raw kernel to
the disk worker. It matches the checked disk prefix, extends it with zeroes
and boots it. The test checks four CPUs, TLS, network startup and the shell.
See the [guest build commands](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#build-the-disk-template-inside-cupid-os).

## History

The [bootstrap log](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/LOG.md)
holds implementation notes and test results. Earlier wiki checkpoints remain
available in the [archived bootstrap page](https://github.com/cupidthecat/cupid-os/blob/c3943915af088cf17dd8d8cef43088d1f9984db4/wiki/Toolchain-Bootstrap.md).
