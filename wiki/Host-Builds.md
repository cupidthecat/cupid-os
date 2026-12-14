# Host builds

Run GNU Make 4.2 or newer from the checkout. Use Python 3.10 or later
for image packaging and the independent checks. Linux needs to run
static i386 executables. On Windows, use PowerShell and native Make.
See [Getting Started](Getting-Started) for QEMU and platform setup.

| Command | Result |
| --- | --- |
| `make` | Check or build the 384 MiB editable `cupidos.img`. |
| `make run` | Check or build that image, then start QEMU. |
| `make all` | Force the release build and prepare the editable image. |
| `make seed-tree` followed by `make -C build/seed all` | Build the staged release disk only. |
| `make src/kernel/network/link/arp.o` | Build one object and copy it beside its source. |
| `make -C toolchain -j4 native-tools` | Build host comparison tools with the host C compiler. |

Use `-j4` or `CUPID_JOBS=4` to cap jobs and `-j1` for a serial build.
Use separate workspaces for simultaneous builds. Stop QEMU before
replacing its disk. The default build keeps an edited work disk while
the host inputs match. If a fresh image is needed, it saves the old
edited disk as `cupidos-saved-*.img`. Guest edits stay on the disk.
`make clean-image` and `make distclean` remove the default image.

## Rebuild the checked tools

| Check | Linux or WSL | Native Windows |
| --- | --- | --- |
| Verify the seed sets | `make verify-bootstrap-seed` | `make verify-windows-bootstrap-seed` |
| Rebuild the hosted tools | `make bootstrap-from-seed` | `make bootstrap-windows-from-seed` |

The rebuild compares stages three and four. Their checked objects and all
six tools must match on the same host. Linux outputs ELF, and Windows
outputs PE. Use a fresh destination to keep an earlier result.

```sh
make bootstrap-from-seed BOOTSTRAP_SEED_OUTPUT=build/bootstrap/linux-2
make bootstrap-windows-from-seed BOOTSTRAP_WINDOWS_SEED_OUTPUT=build/bootstrap/windows-2
```

The `source-inputs.json` digest lets you compare the inputs on both hosts.
The adjacent `.request` files identify jobs and producers. Keep the build
directory when investigating a failed comparison.

## Build and test the SDK

Run `make -C toolchain` to build and install the Linux i386 SDK.
On Windows this uses WSL for the build and a native Windows publisher for
installation. Keep `make.exe` on the Windows path. Use
`CUPID_SDK_JOBS=4` to raise the default two concurrent contract jobs.
The SDK installs under `build/seed/toolchain/build/cupidc-contracts`.

If Windows installation stops after WSL verified the candidate, retry
using the number from the matching `.cupidc-contracts-build-*` directory.

```sh
make -f bootstrap/host/Makefile install-sdk OUTPUT=toolchain/build/cupidc-contracts SDK_STAGE_ID=29991
```

Run `make -C toolchain -j4 test` for the SDK contracts. Run `make test`
for the project checks. After changing build rules, regenerate the
ownership report with `make bootstrap-audit` and run
`make check-bootstrap-audit`. See [CupidBuild](CupidBuild) for trust,
publication and recovery rules, and [Rebuild Cupid OS](Rebuild-Cupid-OS)
for the guest workflows.
