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

Paths below refer to that workspace unless noted. The root Makefile also
exports the OS image and bootloader to the checkout.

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

Run `make -j8 incremental` in the same checkout each time. Use GNU Make
4.2 or newer. Choose fewer jobs on a smaller machine. The first run builds
the objects and saves their hashes in `build/bootstrap/kernel-objects.bin`.
Keep the directory between runs. To start over, remove just that file.

CupidBuild checks the source and the object before allowing reuse. Editing
one C file or embedded program invalidates its own object. A header change
invalidates the shared profile, so expect a larger rebuild. A verified
object can keep its original timestamp. When the source or object bytes
change, Make rebuilds it even if the timestamps match.

The link, kernel checks and image publication still run. Wait for Make to
exit successfully before booting. If the input check fails during the
build, let file edits finish and run the command again. Keep simultaneous
builds in separate checkouts. Use `make all` for a full rebuild or a custom
seed. Both targets write `cupidos.img`.

To boot the image you just built, run `make -C build/seed -o cupidos.img run` from the checkout. This
starts QEMU without rebuilding. It skips all checks, so use it only
after a successful build with no further edits. Plain `make run` starts
a full build first.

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
uses WSL with GNU Make installed. The native Windows rebuild above runs
without WSL.

CupidBuild compiles the first SDK worker with stage four. The worker
builds both contract generations, runs the runtime check and prepares
the manifest. CupidBuild checks the candidate before installing it in
`toolchain/build/cupidc-contracts`. The directory contains 22 executables
and `manifest.json`. An unchanged build only needs to verify the SDK.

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

For a change to build rules, run `make check-bootstrap-audit` and
`python3 -m unittest tests.test_build_graph_audit`. Use `python` on Windows.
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
