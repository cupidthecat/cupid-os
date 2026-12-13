# Build performance

## Choosing a build

| Work | Command | Concurrency |
| --- | --- | --- |
| Edit and boot | `make run` | Eight Make jobs by default |
| Check a release | `make all` | Forced rebuild with the release publisher |
| Verify the kernel twice | `make test-kernel-cupidc-frontier` | Up to eight independent source pairs |
| Rebuild the hosted tools | `make bootstrap-from-seed` | Up to eight compiler workers in Linux generations |
| Rebuild the Windows tools | `make bootstrap-windows-from-seed` | Two compiler workers per approved Windows request |
| Check the graph | `make check-bootstrap-audit` | Up to eight lexical scan workers by default |

Run these commands in the checkout. The frontier and audit scripts also
run directly from `build/seed`. Use `--jobs 1` on
`tools/kernel_cupidc_frontier.py` for serial checking. Custom compiler
runners are serial unless given a job count. Use `CUPID_AUDIT_JOBS=1`
to serialize the graph scan. For a smaller Linux bootstrap set
`CUPID_BOOTSTRAP_JOBS` between one and eight.

## What changed

The [incremental build](HOST-BUILDS.md#rebuild-the-os-after-an-edit)
keeps the seed checks, selected source closures, profile generation
and byte checks in the Cupid tools. [ADR 0557](../adr/0557-verify-local-build-products.md)
describes the receipt. Independent kernel regression jobs start with
larger sources, compile each source twice, recheck the input snapshot
after each invocation and report in the original manifest order.

Compiler binding lookup now reads just the leading name until a match.
It still walks scopes backwards and checks file visibility. Updating
an existing vector element patches the changed bytes in that slot.
The previous implementation allocated a new buffer and copied its
entire prefix and suffix on every update. The guest compiler, rebuilt
hosted compilers and native tools share this code. The installed seed
compiler changes only during a separate seed promotion.

The Linux generation protocol accepts a worker budget in the request.
An eight-worker Windows experiment failed the frozen request check.
The Windows digest covers the two-worker budget, so the driver retains
that value. Each generation still runs the preceding generation's tools
and compares the final two sets of objects and executables.

Graph checks share include lookups within one target graph and cache
syntax tree traversals within each fixed-point check. The lexical scan
merges consecutive file batches in path order. This keeps the first
three examples per feature stable. Windows starts Python workers by
importing the script as `__mp_main__`, which needs the script's local
imports. Small fixture graphs run in the calling process.

## Measurements

These are individual observations on a 20-logical-CPU Windows host
and WSL. Some runs overlapped. Staging, helper compilation, OS builds
and verification were timed separately.

| Operation | Observation |
| --- | --- |
| First source copy after compiling the helper | 217 s before, 71 s after |
| Unchanged source staging | 3.3 s |
| Windows OS build with a staged tree, no reusable objects and a helper rebuild | 433.5 s |
| Unchanged Windows build including staging and export | 9.2 s for 426 reusable objects |
| Windows native comparison tools | 7.5 s for all six |
| Linux hosted bootstrap | 316.7 s including the host driver build |
| Windows hosted bootstrap | 719.1 s including the host driver build |
| Checked kernel regression on Windows | 156.1 s for all 156 sources compiled twice |
| Graph audit | 10.3 s on Windows and 5.1 s on WSL |
| Linux graph regression suite | 146.6 s for 151 tests |
| Guest compiler running through the Linux guest adapter on `kernel/lang/cupidc.cc` | 56.3 s before, 24.3 s after |

The guest adapter emitted the same 287,748-byte object as the checked
Windows compiler. These timings do not estimate total emulated release
time. Rebuild the guest tools to pick up the compiler changes. In QEMU
the rebuilt guest compiler produced the same 40,828-byte `ctool.o` as
the seed and preserved it when the next job named a missing file.
The host's Windows hardware accelerator failed initialization. The guest
test used software emulation.

The earlier file headers changed embedded source lengths and line
numbers. The initial release and local builds both stopped on the old
size policy. Both links and the raw kernel matched between builds.
The three exact sizes were updated. Recompiling the old sources restored
the prior hashes of eleven objects. The current builds agreed on all
440 files checked, including the bootloader, both links, the ISO and
the complete disk. A snapshot boot reached the headless shell. A second
OS rebuild took 584.1 s alongside other checks. Damaging `drivers/ata.o`
and the generated symbol source while preserving their timestamps
triggered a rebuild that reused 425 objects and restored all 440 files
byte for byte in 209.2 s.

The Linux comparison covered 46 objects and six tools per generation.
Windows compared 56 objects and six tools. The independent bootstrap
tests checked every generation request and the stage-three and stage-four
products on both hosts. The Windows graph, artifact-size and layout
suites passed 181 tests together. The frontend suite passed 101 tests
on each host after refreshing source locations and inventory counts.
The compiler regression exercises scope shadowing and verifies that a
duplicate definition preserves the previous object. Receipt tests cover
same-timestamp changes, damaged products, SHA-256 padding boundaries
and the distinction between standard and custom disk publication.
