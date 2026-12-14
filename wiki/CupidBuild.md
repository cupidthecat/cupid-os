# CupidBuild

CupidBuild coordinates checked compiler, assembler, object and linker commands.
It verifies the selected seed cohort, captures the command's inputs, checks
the result and publishes it under an output lock. Failed checks preserve the
existing published output.

## Build inside Cupid OS

On the source work disk, enter `/home/project` and run `exec /disk/b`.
[Rebuild Cupid OS](Rebuild-Cupid-OS) covers single files, Doom modules,
a complete release and all six tools.

## Build the operating system

Run these commands from the repository root:

```sh
make
make -C src/user
```

To rebuild one object, run `make src/kernel/network/link/arp.o`.
Make picks the checked recipe for `arp.cc` and copies `arp.o` back beside it.
Use `make -C toolchain native-tools` for a local build of the six comparison
tools with the host C compiler. They go in `toolchain/build`.

GNU Make schedules the build graph. The checkout stages the logical
source tree in `build/seed`. Plain `make` reuses verified objects and
outputs. Use `make all` for the full release build and editable disk.

## Rebuild the host tools

From the repository root run `make verify-bootstrap-seed`. It checks the
Linux and Windows manifests together and hashes all twelve seed tools.

| Run | Find stage four in |
| --- | --- |
| `make bootstrap-from-seed` on Linux | `build/seed/build/bootstrap/checked-seed/stage-four` |
| `make bootstrap-windows-from-seed` in PowerShell | `build/seed/build/bootstrap/checked-windows-seed/stage-four` |

Each run needs a new directory. To keep an earlier run, pass
`BOOTSTRAP_SEED_OUTPUT=build/bootstrap/linux-2` or
`BOOTSTRAP_WINDOWS_SEED_OUTPUT=build/bootstrap/windows-2`.
Check the final line for the byte comparison of stages three and four.

Run `make -C toolchain` to install the Linux SDK under
`build/seed/toolchain/build/cupidc-contracts`. On Windows, WSL builds and verifies
the SDK. WSL calls `make.exe` to build the current Windows installer with
the checked Windows tools. The installer verifies the candidate again
before replacing the SDK.
CupidBuild compiles the first worker from ten files, builds both sets
of contracts and runs the stage-four runtime check before installation.
You can do all of this without a Python interpreter.

The SDK normally runs two contract jobs at once. To use four, run
`make -C toolchain CUPID_SDK_JOBS=4`. Choose 1 to 8 jobs. The 34 CupidC
object test modules can compile in parallel. The driver compiles last.

GCC, Clang and NASM are optional tools for development builds and comparisons.

The [toolchain reference](Cupid-Toolchain-Reference) shows how to compile,
link and inspect an executable. [Getting Started](Getting-Started) covers
host setup. [Toolchain Bootstrap](Toolchain-Bootstrap) covers staged builds.

## Inspect the command line

Linux or WSL:

```sh
bootstrap/seeds/i386-linux/cupidbuild.elf --help
```

Native Windows:

```powershell
./bootstrap/seeds/i386-windows/cupidbuild.exe --help
```

Keep the six tool images, their manifest, and the reviewed
`bootstrap/seeds/release.json` together. Use the manifest for the host
that executes the command. The normal recipes pass both the manifest
and the release record. CupidBuild checks their identities and tool
hashes before starting a job.

CupidBuild captures the selected source closure and runs the tool on
private inputs. It checks the candidate output, then verifies that the
live inputs still agree before publishing it. An output lock keeps
another publisher from installing a competing result.

A captured path has both a name and a file identity. Before publishing,
CupidBuild checks that the captured files, selected directories, and
recorded absences still match. A file appearing at a path that the job
recorded as missing can invalidate the result.

The publication boundary is one checked output. A failed verification
leaves that output in place. A later step can still fail after an earlier
step in the plan has published its own result.

| Command group | Work |
| --- | --- |
| `assemble-*` | Assembly objects, bootloader, SMP trampoline and ISO pattern |
| `compile-kernel`, `compile-doom` | Normal kernel sources and the Doom profiles |
| `compile-production`, `compile-user`, `link-user` | Generated install tables and external examples |
| `embed-jpeg`, `generate-ksyms`, `flatten-kernel` | JPEG embedding, kernel symbols and flat kernel output |
| `generate-profile-manifest`, `publish-iso-fixture` | Frozen Doom input profile and test ISO publication |
| `verify-artifact-sizes`, `verify-user-abi` | Artifact policy and the user syscall table |
| `verify-sdk` | Hosted SDK artifacts, checkout inputs and reviewed seed |
| `publish-sdk` | Verified SDK installation, rollback and backup retirement |
| `run` | Checked invocation of CupidC, CupidObj or CupidLD |

The source and output paths for normal transform commands follow their declared
build profiles. `run` also requires an operation-specific argument shape.
The Makefiles contain the complete argument and input lists. Use CupidBuild's
own `--help` to inspect the command inventory.

## Run and verify checked jobs

From the checkout, stage the source tree and run the normal checked
targets.

```sh
make seed-tree
make -C build/seed boot/boot.bin
make -C src/user all
```

The first target assembles and checks the boot chain. The user build
compiles and links the three examples with the checked release. To
verify an installed SDK on Linux or WSL, run these commands from
`build/seed` after `make -C toolchain` has completed in the checkout.

```sh
build/host-i386-linux/cupidbuild.elf verify-sdk --root "$PWD"  \
  --output toolchain/build/cupidc-contracts --seed-release bootstrap/seeds/release.json
```

The verifier prints a JSON report after checking the published
artifacts, their source inputs, and the reviewed seed.

## Build a disk image with CupidBuild

After staging the checkout, use `make -C build/seed all` for the checked
release disk. The recipe invokes `cupidbuild image` with the host seed
manifest, release record, bootloader, kernel, and disk geometry. Run
`cupidbuild --help` to see the image command arguments.

The command stages files and WADs, preserves files in a reusable FAT volume,
and keeps the existing image when its bytes match. The geometry must fit the
MBR sector count, the FAT16 volume, and the checked CupidObj template.

## Build a kernel from an installed checkout

Put the source tree on HomeFS, including `bootstrap/guest/kernel.layout`.
Build the guest driver with `make -C bootstrap/guest guest-build` and stage
`build/guest-engine/cupidbuild-guest.elf` on the boot disk as `/b`.

Write these two lines to the checkout's `cupidbuild.job`.

```text
project-kernel
kernel-project.job
```

Write the layout path on the first line of `kernel-project.job`. Append
the options you need in this order.

```text
bootstrap/guest/kernel.layout
objects tmp
image 200
stage disk-assets
```

From the Cupid OS terminal, enter the checkout and run `exec /disk/b`.
CupidBuild reads the checked compiler options and ordered source list,
then assembles, compiles, and links the kernel. It creates `build` if
needed. Omit `objects tmp` to save intermediate objects there. Omit
`image` and `stage` to save `build/disk-prefix.img`. With `image 200`, the
complete result is `build/cupidos.img`.

The checkout needs the kernel sources, headers, assembly, and assets
named by the layout and their includes. The build uses the bootloader
and linker script from the same checkout. The section below describes
the optional FAT16 staging file.

## Build a disk inside Cupid OS

A guest kernel job can write a complete bootable disk to HomeFS. Put
`image 200` after any `root` and `output` lines and before the object
list to write a 200 MiB `cupidos.img`. HomeFS saves the populated part of
the image and supplies any zero-filled tail when read. Leave space on the
working disk for any previous copy.

To stage files into the new FAT16 volume, put `stage /home/disk-assets`
after the image line. In that manifest, write an absolute path to an
existing file, then its absolute path inside the new image. Repeat for
each ISO, WAD, or other file. A failed stage preserves the previous image.
For a local project, use `stage disk-assets`. Source paths may be relative
to the project or absolute VFS paths. Keep large source assets on the
working FAT16 volume and name them under `/disk` to leave HomeFS memory
available for the checkout and its builds.
[Guest disk job and boot checks](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#save-a-complete-disk-image)

## Prepare a source work disk

The source work disk keeps an editable checkout and CupidBuild together.
Prepare it on Windows, Linux or WSL, then boot it to edit and build in Cupid OS.
Run `exec /disk/b` in `/home/project` to build the release disk. Run it in
`/home/project/src/user` to build the three user programs. Each plan writes
to its own `build` directory. To rebuild the toolchain itself, run
`exec /disk/b` in `/home/project/bootstrap/guest/selfhost`. Its
`build` directory holds CupidC, CupidASM, CupidDis, CupidLD,
CupidObj and CupidBuild. Use the new `cupidbuild.elf` from a project
directory to build it with the tools you just compiled.
From `/home/project`, that executable builds the kernel and release disk.
[Prepare and boot the work disk](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#keep-a-bootable-source-work-disk)

Once the guest has built the tools and kernel, it can publish another
editable work disk at `/home/project/build/work.img`. Export and verify
the release before freeing its HomeFS copy. The fixed-point checker can
compare the release with a hosted image. [Publish the next work disk](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#publish-the-next-source-work-disk-inside-cupid-os)

The host QEMU check can save the first tool generation as a verified HomeFS
snapshot. Use it to run the second generation in a separate boot.
[Check both tool generations](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#rebuild-the-guest-tools-from-the-work-disk)

## Verify a saved release disk

An image with the checked `hello.iso` and Freedoom WAD can be tested
on the host with QEMU. Run `git lfs pull` if the checkout has a pointer
in place of the WAD. The check boots private copies on four CPUs,
runs the shell tools, reads the staged ISO, checks a Notepad edit and save,
and runs the Freedoom `demo1` timedemo. The Notepad check puts a small
CupidC launcher and the text fixture on a private copy. Doom must open
the staged WAD, complete all 7,117 game ticks, and return to the shell.
The release built from the installed source tree passed that check on
four CPUs under Windows and WSL. [Release results](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREEDOOM-RUNTIME.md#full-installed-tree-release-2026-12-02)

```sh
python3 bootstrap/guest/check_guest_release_runtime.py build/guest-engine/checked-release.img
```

Use `--notepad-source toolchain/cupidc/cupidc_frontend.cc` to check a full
source file. The guest edits and saves a private copy, then the host
compares each byte with the expected edit.

Use `--programs-only`, `--notepad-only`, or `--doom-only` to run one check.
If QEMU misses keystrokes, increase `--key-pause`. The Windows Notepad
check passed with `--key-pause 2.4` while other guests were running. The
installed-tree replay accepts `--release-output` to save the image after
comparing every byte with the hosted build and booting it. The runtime check can
then use the saved image on another host.
[Replay and export commands](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md#prepare-kernel-requests-in-cupidbuild)

## When a command fails

Read the first diagnostic and keep the last verified output.

- For a seed or release mismatch, restore the complete checked seed set
  for the current host. Run `make verify-bootstrap-seed` before retrying.
- If inputs changed during a run, finish saving the edits and rerun with
  a single writer in the checkout. If the output is busy, let the owning
  process finish and close anything holding the file open.
- For a failed hosted generation, keep its log and request files. Start
  the retry in a fresh output directory.
- If SDK installation on a Windows drive stopped after WSL prepared a
  verified candidate, retry the install with the candidate's stage ID.
  [SDK installation and recovery](Host-Builds#build-and-test-the-sdk)
- For a failed guest build, check the current directory, the job
  filenames, and available space in HomeFS. Each checked publication
  protects its previous output if that step fails. Earlier successful
  steps can already have published files.

[Architecture](Architecture) describes the tool adapters and object formats.
[ELF Programs](ELF-Programs) covers the separate user-program build and loader.
