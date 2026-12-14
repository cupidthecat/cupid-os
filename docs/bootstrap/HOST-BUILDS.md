# Rebuild the host tools

Run GNU Make from the repository root. The checked binaries under
`bootstrap/seeds` are the starting point. Linux needs support for static
i386 executables. On Windows use PowerShell and a Windows build of Make.

## Source paths

Edit `src/` and `toolchain/` in the checkout. Make prepares `build/seed`
using the [source map](SOURCE-LAYOUT.md). It compares file contents before
updating a staged file. To run a host script that needs the seed names,
run `make seed-tree` and then `cd build/seed`. Keep the staged files
together. A fresh workspace takes longer to prepare.

Paths below refer to that workspace unless noted. The root Makefile publishes the editable disk
and exports the bootloader to the checkout.

## Build one object or a native tool

From the checkout, run `make src/kernel/network/link/arp.o`. Make looks
up the checked recipe and copies the finished object beside `arp.cc`.
You can request several objects in one command.

Run `make -C toolchain -j4 native-tools` for all six host comparison tools.
This target uses the host C compiler and the reorganized source directories.
It writes to `toolchain/build` and leaves `bootstrap/seeds` alone. For
one tool, use `make -C toolchain build/cupidbuild` on Linux or
`make -C toolchain build/cupidbuild.exe` on Windows.

The rebuilt CupidBuild accepts checkout paths for `compile-kernel`,
`compile-production` and `compile-user`. A user program under `src/user`
needs an output under `src/user`. A missing checkout header stops the
compile even when the old tree still has a copy. The frozen input bundle
keeps its original names so the same include directives work on both hosts.
Doom's directory scan and full OS and SDK builds still use `build/seed`.

## Rebuild the OS after an edit

From the checkout, use GNU Make 4.2 or newer. Keep the same build directory
between runs and use a separate checkout for each simultaneous build.

| Command | Work performed |
| --- | --- |
| `make` or `make incremental` | Build the OS, guest worker and editable disk, reusing verified outputs. |
| `make run` or `make run-headless` | Check or build the image, then start QEMU once. |
| `make all` | Force the release build and prepare the editable disk. |
| `make -j4` or `make CUPID_JOBS=4` | Limit the build to four jobs. Use `-j1` to serialize it. |

The default `cupidos.img` is a writable 384 MiB work disk. It needs Python
3.10 or later for packaging. The checked release remains at
`build/seed/cupidos.img`. To build just that release, run `make seed-tree`
and `make -C build/seed all`. Custom seeds, disk geometry and explicit
output paths select the release rules. Use a separate output name
when experimenting with release options to protect your work disk.

Stop QEMU before building in the same checkout. If host inputs match,
Make keeps the existing work disk after checking its boot area, HomeFS
structure and worker. If the host project changes, Make verifies the new
disk before replacing the old one. A disk changed since publication or
without a matching receipt is copied to `cupidos-saved-*.img` first.
Guest edits stay on that disk. They do not merge into the host checkout.
Explicit `clean-image` and `distclean` still delete the default disk.

### How the default image is checked

The checkout wrapper runs the guest worker build after the checked release.
It checks the project layout against the Make recipes and verifies the
guest tool plans before writing HomeFS. The release asset list uses
`/disk/hello.iso` and the normal `/disk/wads` names so those files remain
available to programs and to both guest disk jobs. The build graph audit
still describes the staged release. It excludes checkout packaging.

In the first four-CPU QEMU run, creating `/home/bin` at startup triggered a
36 MB HomeFS rewrite before desktop initialization. The host and guest
archive writers now include that empty directory. The Linux checkout test
reproduced the host archive byte for byte and preserved the old archive
on eight rejected requests.

Paint was installed in `/bin`, but the scanner expects `//icon:` without
a space after the slashes. Shortening the directives alone changed the
flat kernel size and tripped the size check. The new tooltip describes
bitmap editing and keeps the source at its original length. The exact
artifact policy remains unchanged.

The WSL build passed all 16 size checks and the release graph audit.
A readback matched 1,568 inventory entries, including the inventory
itself, and counted 1,587 project files with plans and assets. The
worker and ISO matched the host copies. Four-CPU QEMU reached the
desktop without rewriting HomeFS, registered Paint and ran it in
fullscreen after a mouse click. A repeat Make run reused 449 objects and
the editable disk. The checkout tests also cover a failed readback and
a refresh with guest edits.

### Build scheduling

Single goals use up to eight jobs by default. An explicit job count or
parent Make jobserver takes precedence. The same default applies to
`make -C toolchain native-tools`. Combined goals retain Make's scheduling.

The first incremental build uses the checked tools to compile a local
CupidBuild executable. It still runs the release compiler, assembler,
linker, object tools and disassembler. The driver verifies both seed sets
and records hashes in `build/seed/build/bootstrap/kernel-objects.bin`.
Delete just that receipt to start a fresh incremental build.

The driver checks bytes even when timestamps match. Kernel objects use
the header lists from the compiler's checked input table. Doom uses the
full discovered header profile. Embedded programs and assets depend on
their own contents. A change to the build rules or local publisher
invalidates the object set.

An unchanged kernel can skip both links, symbol generation and flattening
when all its inputs and products match. The 200 MiB release with
FAT starting at sector 20480 and no WADs can also be reused after a
complete hash check. Custom disks and WAD builds still run the image
publisher. If QEMU wrote to the staged disk, the next build checks the
kernel independently and republishes the disk. If inputs change during
compilation, let the edits finish and rerun Make.

See [build performance](BUILD-PERFORMANCE.md) for the measured costs,
worker limits and regression commands.

## Work on the bootstrap driver

Run `make -f bootstrap/host/Makefile verify` to build the driver and
check both seed sets. The driver links two objects from
`toolchain/cupidbuild/`. The file reader owns the input bytes and hashes.
The receipt module matches those hashes to saved objects. Editing either
module or its header invalidates the previous receipt.

## Rebuild the six programs

| Host | Command | Output directory |
| --- | --- | --- |
| Linux | `make -j4 bootstrap-from-seed` | `build/bootstrap/checked-seed` |
| Windows | `make -j4 bootstrap-windows-from-seed` | `build/bootstrap/checked-windows-seed` |

Both targets verify the Linux and Windows manifests and all twelve seed
binaries. To check just the seeds, run `make verify-bootstrap-seed`.

The build needs a new directory. To keep your first result and build
again, use one of these commands.

```sh
make bootstrap-from-seed BOOTSTRAP_SEED_OUTPUT=build/bootstrap/linux-2
make bootstrap-windows-from-seed BOOTSTRAP_WINDOWS_SEED_OUTPUT=build/bootstrap/windows-2
```

Look for `Stages three and four match byte for byte`. The tools are in
`stage-four`. Each stage uses its predecessor's compiler, assembler,
linker, disassembler and build scheduler. CupidBuild compares the full
set of object files and all six executables. Linux produces ELF files
and Windows produces PE files. Compare generations on the same host.

`source-inputs.json` records the size and SHA-256 of each source.
Compare its digest across hosts to check that both started from the
same files. The adjacent `.request` files record the jobs and producer
hashes for each stage. A failed build leaves its directory for inspection.

## Build the SDK

Run `make -C toolchain`. The SDK contains Linux i386 programs, so Windows
uses WSL with GNU Make installed. Keep `make.exe` on the Windows path
so WSL can build the Windows installer. The native Windows rebuild above
runs without WSL.

The SDK runs two contract jobs at a time by default. Use
`make -C toolchain CUPID_SDK_JOBS=4` to run four. Choose 1 to 8
according to available memory. The 34 CupidC object test modules share
those slots. Only the small driver compiles alone after the queue drains.

CupidBuild compiles the first SDK worker with stage four. The worker
builds both contract generations, runs the runtime check and prepares
the manifest. CupidBuild checks the candidate before installing it in
`toolchain/build/cupidc-contracts`. The directory contains 22 executables
and `manifest.json`. Make builds the host verifier with the checked
tools and reuses it while its inputs match. This lets the verifier
read all 53 contract object records, including the CupidC and CupidDis modules.
An unchanged SDK skips compilation and runs verification.

On a Windows drive, WSL checks the candidate and the Windows copy of
CupidBuild installs it. If installation stops after verification, you can
retry from the repository root in WSL. For example, if the completed
directory ends in `-29991`, run

```sh
make -f bootstrap/host/Makefile install-sdk OUTPUT=toolchain/build/cupidc-contracts SDK_STAGE_ID=29991
```

Use the number from your own directory under `toolchain/build`. The
installer checks the candidate again before replacing the installed SDK.

## Run tests in parallel

Run `make -C toolchain -j4 test` to check the SDK and run eight groups of
compiler and tool tests. Each command checks its own copy of the SDK.
The self-host links share one group. The native integration tests start
when all eight groups pass. For easier reading, add `--output-sync=line`.
Use `-j1` to run the groups one at a time.

After changing build rules, run `make check-bootstrap-audit` from the
checkout. It checks the SDK worker's compile and link tables against
the publisher's plans. Run `python3 -m unittest tests.test_build_graph_audit`
in `build/seed` to test the staged rules. Use `python` on Windows.
The fixed-point test checks invalid inputs in separate temporary trees.
It uses up to four processes by default. Set `CUPID_AUDIT_JOBS=1` to run
them in sequence.

The repository-wide test command is still `make test`.

## Check the result independently

The build uses no Python interpreter. The SDK manifest still records
seven Python sources for compatibility with the existing verifier.
Keep those files in the checkout.

To check the job requests, input hashes and output bytes with the
independent test reader, run one of the following after a full build.

```sh
CUPID_BOOTSTRAP_RESULT=build/bootstrap/checked-seed python3 -m unittest tests.test_host_bootstrap
```

```powershell
$env:CUPID_BOOTSTRAP_RESULT = 'build/bootstrap/checked-windows-seed'
python -m unittest tests.test_host_bootstrap
```

To test a live edit, set `CUPID_TEST_SOURCE_DRIFT=1` when running the
tests. This starts another generation in a temporary directory and edits
only its private copy of `link.ld`. The driver must stop before stage three.
Set `CUPID_SDK_RESULT=toolchain/build/cupidc-contracts` to check an installed
SDK. To compare the worker bundle and manifest plan, set
`CUPID_SDK_WORKSPACE` to the matching `.cupidc-contracts-build-*` directory
under `toolchain/build`. You can delete that directory after the checks.

A successful rebuild proves that the current sources reproduce themselves.
It leaves the checked seeds alone. The separate release checks in
`tools/bootstrap_toolchain.py` and `tools/cupidc_toolchain_contracts.py`
still test behavior and compare candidate tools with a reviewed release.
