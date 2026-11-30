# Cupid Toolchain bootstrap

Cupid OS builds with checked CupidC, CupidASM, CupidLD, CupidObj, CupidDis,
and CupidBuild tools. Hosted toolchain fixed points have been verified on
Linux and Windows. Building and maintaining the complete system inside
Cupid OS remains unfinished.

## Current boundaries

- The normal OS and user builds run through Cupid tools. GNU Make schedules
  the work, and CupidBuild publishes the disk image. The supported graph
  has 455 transforms, of which 453 use CupidBuild. The other two publish and
  verify the hosted SDK contracts through Python.
- Both installed seeds come from the same 141-file source snapshot. Cold
  builds on Windows and WSL produced matching disk images and user programs.
  Ubuntu 24.04 outside WSL matched the disk, rebuilt the hosted toolchain,
  and passed the four-CPU shell and ISO checks.
  [Ubuntu run](https://github.com/cupidthecat/cupid-os/actions/runs/46343812978)
  A fresh WSL checkout built all 16 checked artifacts with failing
  stand-ins for GCC, NASM, Clang, GNU assembler and linker tools. The build
  called none of them. Its 200 MiB image booted on four CPUs and ran `ls`.
- Cupid OS rebuilt and ran CupidC, CupidASM with CupidDis, CupidLD, CupidObj,
  and CupidBuild inside the guest. A 19-request plan rebuilt 431 pass-one
  objects, including Doom. It generated the symbol object between the two
  links and wrote a disk prefix. The read-only ISO replay and the
  editable HomeFS replay each produced eleven matching outputs. Their
  rebuilt disks booted with four CPUs and ran `ls`. A later fresh
  installed-tree run rebuilt 431 objects from 804 inputs and published
  the entire 200 MiB disk with the checked ISO. All eleven products
  matched the host build, and the saved image booted on four CPUs.
  The guest disk worker also saved a complete 200 MiB image with the
  checked ISO and Freedoom WAD. It matched the hosted reference, reopened
  after reboot, and booted on four CPUs. The working HomeFS container used
  40,792,903 bytes on FAT16. A later link-only replay with the streaming
  HomeFS writer saved a 70,257,293-byte container. Its 200 MiB image with
  both assets matched the host reference and booted on four CPUs.
- An installed checkout can use `project-kernel` to prepare its kernel
  requests in CupidBuild. The checked layout lists 431 objects in link
  order and carries the compiler profiles and installation inputs.
  A four-CPU guest verified the path with a kernel fixture and staged
  32 MiB image. The full replay with block-backed HomeFS then rebuilt all
  431 objects from 804 checkout files and published a 200 MiB release with
  both assets. All eleven products matched the hosted build. The exact disk
  booted on four CPUs and passed the shell, ISO, and Notepad checks on
  Windows and WSL.
  The [guest build record](FREESTANDING-COMPILER-ENGINE.md#prepare-kernel-requests-in-cupidbuild)
  gives the setup and replay command. `--prepare-work-disk` saves a
  bootable 384 MiB working disk with the editable checkout and CupidBuild.
  The same disk can be used for later edits and builds from the terminal.
- A separate guest plan built `cat`, `hello` and `ls` in one command. Each
  program ran from HomeFS. Linux or WSL still prepares the plans and
  media for these checks. The [guest build record](FREESTANDING-COMPILER-ENGINE.md)
  has the replay commands.
- The shell compiler supports halfword storage, integer array lists, and
  typed native calls. The shell can inspect saved raw files with CupidDis.
  The [capability matrix](CAPABILITY-MATRIX.md) lists remaining language gaps.
- Doom passed the keyboard, save-name, and reboot checks. Freedoom completed
  a four-CPU timedemo on November 24 using the 64 MiB guest-matched image.
  Windows and WSL later completed the same 7,117 game ticks on a 64 MiB
  reference with the streaming kernel. The earlier 200 MiB image reached
  graphics and started the demo on both hosts, then reached both test
  deadlines. Interactive gameplay and audio checks remain open.
- TempleOS is read-only reference material and is excluded from build counts.

See the [ownership audit](ACTIVE-SOURCE-AUDIT.md),
[capability matrix](CAPABILITY-MATRIX.md) and
[host dependencies](HOST-DEPENDENCIES.md) for measured scope and limitations.
The [source layout inventory](SOURCE-LAYOUT.md) tracks files over 2,000 lines.
The [checkpoint history](HISTORY.md) preserves earlier results and failures;
its dated counts describe those checkpoints.

## Build and verify

The [getting started guide](../../wiki/Getting-Started.md) covers dependencies
and platform setup. The normal image build is:

```sh
make -j2 all
```

Useful verification entry points:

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
