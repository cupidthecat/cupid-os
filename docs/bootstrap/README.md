# Cupid Toolchain bootstrap

Cupid OS builds with checked CupidC, CupidASM, CupidLD, CupidObj, CupidDis,
and CupidBuild tools. Linux and Windows have verified hosted toolchain
fixed points. Cupid OS has rebuilt its guest tools and published both a
release disk and an editable work disk. A full guest rebuild reproduced
all 384 MiB of its starting work disk from source.

## Build on a host

The [source map](SOURCE-LAYOUT.md) lists the checkout paths. Make stages
the names used by the checked tools under `build/seed`. Run standalone
host scripts from that directory after `make seed-tree`.


For repeated OS builds, run [`make`](HOST-BUILDS.md#rebuild-the-os-after-an-edit)
from the repository root. The first build records the objects, kernel
and standard disk for later runs. Use `make all` to force the release build
and prepare the editable disk.

GNU Make schedules the normal OS and user builds. It builds a local
CupidBuild for the [shell and its compiler](SOURCE-LAYOUT.md#moves-and-splits).
CupidBuild runs the checked recipes. On both hosts, the
checked seed schedules SDK stage two and each later generation uses its
predecessor's CupidBuild.
The [host build guide](HOST-BUILDS.md) covers the native toolchains and
the Linux SDK. CupidBuild checks both seeds, captures the sources, builds
the first SDK worker and compares the later generations. Python remains
available for independent tests.
The Linux and Windows seeds come from the same 144-file source snapshot.
Both compiler seeds pass the i386 checks for unions by value and
records passed through variadic calls. A compiler rebuilt from source
also supports [automatic bit-field initializers](../adr/0554-initialize-automatic-bit-fields.md).
The checked seeds still reject them.
Cold builds on both hosts matched the kernel and user programs. Ubuntu 24.04
also reproduced the disk and passed the four-CPU shell and ISO checks.
A WSL build passed all sixteen size checks with GCC, NASM, Clang and GNU
binutils replaced by commands that fail if called.
[Ubuntu run](https://github.com/cupidthecat/cupid-os/actions/runs/46343812978)

`make sync-demos`, `make sync-user` and the user runtime check use checked
CupidBuild to stage files on the existing FAT16 disk. The command derives
the disk size from the image, keeps the boot region and publishes the
completed copy in one transaction.

## Rebuild the host tools

Use a fresh output directory for each run.

| Target | Result |
| --- | --- |
| `make verify-bootstrap-seed` | Check both manifests and all twelve seed tools |
| `make bootstrap-from-seed` | Rebuild Linux ELF tools and compare stages three and four |
| `make bootstrap-windows-from-seed` | Rebuild and compare native Windows PE tools |
| `make -C toolchain` | Build and install the Linux SDK, using WSL on Windows |

## Build inside Cupid OS

Run `make run` in the checkout. The default 384 MiB `cupidos.img` contains
the editable project in HomeFS and the combined guest toolchain at `/disk/b`.
The checked tools build the worker. Python packages the checkout and verifies
the staged files. See the [installed program inventory](INSTALLED-BIN-INVENTORY.md)
for the boot paths and the [source layout](SOURCE-LAYOUT.md) for edit paths. The ISO and any WADs remain at their runtime paths on FAT16.

Open `/docs/19BUILD.ctxt` in Notepad for the installed build manual.
Open Terminal with `Ctrl+Alt+T`, change to a directory below and run
`exec /disk/b`. See [guest builds](GUEST-BUILDS.md) for examples or
[prepare a separate work disk](FREESTANDING-COMPILER-ENGINE.md#keep-a-bootable-source-work-disk)
for a fixed-point check.

| Guest directory | What it builds |
| --- | --- |
| `/home/project` | A release disk in `build/cupidos.img` |
| `/home/project/src/user` | `cat.elf`, `hello.elf` and `ls.elf` |
| `/home/project/bootstrap/guest/selfhost` | CupidC, CupidASM, CupidDis, CupidLD, CupidObj and CupidBuild |

After building the tools and kernel, save your edits and use the work
disk project to publish the next editable disk.
[Guest publication and host export](FREESTANDING-COMPILER-ENGINE.md#publish-the-next-source-work-disk-inside-cupid-os)

The installed kernel project rebuilt 431 pass-one objects from 804
checkout files, including Doom. It generated the symbol object between
two kernel links and published the 200 MiB disk with the ISO and Freedoom
WAD. All eleven products matched the hosted build. The release passed
shell, ISO and Notepad checks on Windows and WSL. [Release build and readback](FREESTANDING-COMPILER-ENGINE.md#full-installed-tree-release)

The editable user project rebuilt twice in Cupid OS. All three programs
ran, and their objects and executables matched the host. The rebuilt
CupidBuild also published a byte-identical OS release. Cupid OS later
rebuilt the standalone CupidDis worker from the source ISO. Its objects,
executable and report matched the hosted build.
[Rebuild the guest tools](FREESTANDING-COMPILER-ENGINE.md#rebuild-the-guest-tools-from-the-work-disk)

The rebuilt tools also published a byte-identical copy of their starting
work disk. A four-CPU VM booted it, rebuilt all three user programs and
ran `hello.elf`.
[Reproduce the source work disk](FREESTANDING-COMPILER-ENGINE.md#publish-the-next-source-work-disk-inside-cupid-os)

## Remaining checks

Shell CupidC accepts nested array lists, inferred outer bounds and
character rows initialized from strings. Feature 24 checks these and
short-circuit evaluation in JIT and saved ELF mode.
[Array layout and logical expressions](../adr/0551-initialize-shell-array-rows.md)
The [capability matrix](CAPABILITY-MATRIX.md) tracks language support.

After a host image build, run `python3 bootstrap/guest/check_guest_cupid_corpus.py`
to compile the embedded commands and demos in a four-CPU guest. The
[output check](../adr/0553-check-complete-shell-executables.md) verifies
each write, ELF segment layout and final file length.
The same run checks JIT results for top-level execution, class methods, `#exe`,
`new` and `del`, register hints and double precision. It runs the float,
SIMD and inline CupidASM demos through both JIT and saved ELF execution.
Saved ELFs also exercise top-level execution, class methods,
`new` and `del`, and register hints.
The full double demo runs in both modes, including its REPL calls from a
saved ELF. A second saved ELF exercises updates through floating-point
pointers and record members.
[JIT and saved image regions](../adr/0531-separate-shell-jit-from-saved-cupidc-images.md)
The assembly runtime check calls the REPL from both shell CupidASM
modes and runs the saved program twice to check lease release.
[Saved CupidASM stack](../adr/0532-size-saved-cupidasm-stacks-for-repl-calls.md)
Shell JIT and AOT require each conditional group to close in its own file.
Both shell modes use eight bytes for `long long`, `I64` and `U64`.
The wide-integer demo checks storage, division, updates, calls and
conversions to and from `float` and `double` in both modes.
[Wide floating conversions](../adr/0529-convert-wide-shell-integers-and-floating-values.md)
The same demo checks arithmetic compound assignment with floating operands
on unsigned words and array elements.
[Integer compound assignments](../adr/0535-use-floating-arithmetic-for-shell-integer-compounds.md)
It also checks floating input in a plain byte store, a signed local
initializer and a static halfword array.
[Integer stores and initializers](../adr/0536-convert-floating-values-at-shell-integer-stores.md)
The demo also initializes two floats and two doubles in shared local
declarations. [Floating local declarations](../adr/0537-initialize-comma-separated-floating-locals.md)
The same demo calls a const callback slot and writes through a const
pointer to writable data. JIT and AOT reject reassignment of const
pointers, including pointer members of const records.
[Const pointer qualifiers](../adr/0539-keep-const-qualifiers-on-shell-pointers.md)
The demo reads through a callback that returns `const int *`. Direct
calls, callbacks and methods retain const qualifiers on their results.
[Pointer result qualifiers](../adr/0540-keep-const-qualifiers-on-shell-call-results.md)
Both shell modes compile and run a guest fixture with 1,800 functions
and 400 methods. [Function symbols](../adr/0541-retain-one-symbol-per-shell-function.md)
Integer constant expressions keep both words through array bounds,
enumerators, static initializers and switch labels. The guest corpus
also runs the nested switch and loop demo.
[Wide constants and switch dispatch](../adr/0530-keep-wide-constants-in-shell-cupidc.md)
Standalone and hosted CupidC pass supported C structs and unions through
fixed and variadic i386 calls. GNU mode can read them with `va_arg`.
[Record arguments and `va_arg`](../adr/0526-pass-records-through-i386-variadics.md)

The checked CupidC emits 1,765 bytes of i386 code for the three user
examples. Packing short argument lists saves 210 bytes on top of the
callback-forwarding change. GCC 15.2 at `-O2` emits 963 bytes for the
same sources. The 20 percent code size target is still open. It tracks
optimization separately from the guest's ability to build and boot the OS.
[Short cdecl argument lists](../adr/0543-pack-short-cdecl-argument-lists.md)

The full installed-tree release finished all 7,117 ticks of Freedoom's
`demo1` and returned to the shell on Windows and WSL. Both hosts also
captured AC97 audio during interactive runs of the same 200 MiB release
with four CPUs. A separate check saved and reloaded a game on both hosts
across two boots. Four-CPU guests turned the camera with USB and PS/2 mice.
Smooth playback still needs a check.
[Freedoom results by disk](FREEDOOM-RUNTIME.md)

The [ownership audit](ACTIVE-SOURCE-AUDIT.md) excludes the read-only
TempleOS reference. See [host dependencies](HOST-DEPENDENCIES.md),
the [source layout inventory](SOURCE-LAYOUT.md) and the
[checkpoint history](HISTORY.md) for the supporting records.

All project C sources use `.cc`. Hosted C fixtures select C explicitly.
See the [source suffix decision](../adr/0513-use-cc-for-retained-c-sources.md).

## Build and verify

The [getting started guide](../../wiki/Getting-Started.md) covers dependencies
and platform setup. The normal image build is:

```sh
make -j2 all
```

To check shell redirection on Linux, boot a snapshot of that image.
The test writes a CupidC program and an assembly file in the guest,
then checks the result and both instructions.

```sh
CUPID_SHELL_TEST_IMAGE=cupidos.img python3 -m unittest tests.test_shell_redirection
```

Other checks run from the repository root.

```sh
make test
make check-bootstrap-audit
make verify-bootstrap-seed
make verify-windows-bootstrap-seed
make bootstrap-from-seed
make bootstrap-windows-from-seed
```

The last two reconstruct the hosted tools from checked seeds. Their reports
record stage comparisons and behavior checks; they do not prove that the
complete OS can rebuild itself from inside the guest.

The full QEMU runtime smoke waits for the USB keyboard and mouse before
opening Terminal. It checks each command's output and waits for Terminal
to finish before typing the next command.

The frontier suite includes Doom's missing-WAD check. If Doom opens an
IWAD, the suite reports the fixture error as soon as Doom selects it.
Start with a
fresh image path and build its fixtures with
`make -j2 all test_usb_partitioned.img OS_IMAGE=build/frontier.img WAD_SRCS=`.
See the [Freedoom runtime checks](FREEDOOM-RUNTIME.md) for a release disk
with the WAD staged.

## Records

- [Remaining formatting fixtures](REMAINING-FORMAT-FIXTURES.md): bounded user
  profile readback, exact producer snapshot and paired complete user checks.

- [Freestanding compiler engine](FREESTANDING-COMPILER-ENGINE.md) covers the
  ELF loader, compiler-source ISO, standalone workers and kernel replay.

- [Keyboard FIFO repair](KEYBOARD-FIFO-REPAIR.md): shared reader cursor, checked
  tool fixtures, complete kernel rechecks and the 31-command guest frontier.

- [Source formatting](CUPIDC-SOURCE-FORMATTING.md): the configured `.cc` style,
  include dependencies, source-driven checks and remaining verification.

- [Cold qualified-tool builds](FORMATTED-COLD-CONSUMERS.md): matching Linux and
  Windows objects and images, user builds and four strict private boots.

- [External observer authority](PRIVATE-WIDE-EXTERNAL-OBSERVERS.md): distinct
  retained roots, exact selection, actual post-install rollback and original
  path-rebinding checks in the current private wide adapter.

- [Coalesced wide-input checks](PRIVATE-COALESCED-WIDE-INPUTS.md): one complete
  frozen-set walk per live-input call, with counted rejections and full clean
  image checks.

- [Source-free publication](PRIVATE-SOURCE-FREE-PUBLICATION.md): explicit input
  registration, unchanged legacy capture, exact constructor extraction and
  complete staged images through the normal Windows bridge.

- [Filesystem-aware fixtures](FILESYSTEM-VERIFICATION-FIXTURES.md): synchronized
  parent-drift checks, actual DrvFS exclusion and current include counts.

- [Verification across seed generations](FINAL-REPLAY-VERIFICATION-FIXTURES.md):
  explicit release authority, exact sealed inputs, boot prefix comparison and
  historical Windows compatibility, with full-replay limits retained.

- [Doom keyboard and handoff](DOOM-KEYBOARD-AND-HANDOFF.md): complete key mapping,
  default save-name input, physical save/reboot checks and clean shell return.

- [SDK owner-seed context](SDK-OWNER-SEED-CONTEXT.md): exact captured-plan support,
  original full publication failures and native/Cupid-built policy checks.
- [Four SDK publications](SOURCE-OWNER-SDK-PUBLICATIONS.md): complete paired
  ordinary/long builds, retained stage pairs and actual author replays.
- [Current private wide stores](PRIVATE-WIDE-STORES-CURRENT.md): retained
  extents, precise timestamps, executable marking and concurrent store checks.
- [Current checked-output transfer](PRIVATE-OUTPUT-TRANSFER-CURRENT.md): retained
  input custody, complete-payload publication and producer rejection checks.
- [Registered-input ranges](PRIVATE-REGISTERED-INPUT-RANGES.md): bounded reads,
  complete retained images, precise metadata checks and real mixed-thread calls.
- [Retained image publisher](PRIVATE-RETAINED-CHECKED-PUBLISHER.md): actual checked
  templates, complete image parity and guarded rejection in one private caller.
- [Retained FAT16 staging](PRIVATE-RETAINED-STAGED-PUBLISHER.md): complete staged
  image parity, failed-stage publication checks and a strict private guest boot.
- [Private Windows store bindings](PRIVATE-WIDE-STORE-WINDOWS-BRIDGE.md): normal
  build configuration, two added imports and native/Cupid-built rejection checks.
- [Source-owner integration](SOURCE-OWNER-INTEGRATION.md): producer plans,
  flexible members, compiler-first stages and remaining acceptance.
- [Public bootstrap entries](SOURCE-OWNER-PUBLIC-ENTRYPOINTS.md): historical
  fixtures, paired full CLI checks and both native Make reconstructions.
- [Current fixture inventories](SOURCE-OWNER-INVENTORY-FIXTURES.md): exact source
  counts, observer-worker selection and paired native/Cupid-built checks.
- [Image-profile fixtures](SOURCE-OWNER-IMAGE-PROFILE-FIXTURES.md): historical
  imports, checked worker links and portable verification dependencies.
- [Native verification fixtures](SOURCE-OWNER-NATIVE-ORACLE-FIXTURES.md): current
  frontend/object goldens, portable native inputs and required Make flags.
- [Worker/kernel fixture closure](SOURCE-OWNER-WORKER-KERNEL-FIXTURES.md): actual
  current Windows tools, 33 executable coordinator checks, native-storage kernel
  replay and checked frontier cases.
- [Private integer updates](PRIVATE-INTEGER-UPDATES.md): typed lvalue mutation
  with paired-host source checks and installed JIT/AOT evidence.
- [Private pointer difference](PRIVATE-POINTER-DIFFERENCE.md): signed element
  counts, diagnostics, native compiler tests and Windows guest evidence.
- [Implementation log](LOG.md): changes, test evidence and failed approaches.
- [Migration matrix](MIGRATION-MATRIX.md): tool ownership by source cohort.
- [Source layout](SOURCE-LAYOUT.md) tracks files over 2,000 lines.
- [Active build audit](audits/active-build.json): machine-readable graph;
  regenerate it and its summary with `make bootstrap-audit`.
- [Baseline procedure](BASELINE.md): reproducible optional host-oracle captures.
- [Architectural decisions](../adr/): stable design decisions.
- [User and developer wiki](../../wiki/Home.md): supported commands and features.

Each toolchain capability needs positive and useful negative tests. Ownership
moves only after the replacement build and relevant guest checks pass. Keep
source-head experiments, installed seeds and production ownership distinct
when recording evidence.
