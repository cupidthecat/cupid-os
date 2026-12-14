# What the bootstrap tests established

Use the [release checks](Release-checks) to test a new revision.
The experiments here explain why the project keeps several different
checks. The links preserve the original measurements and failure cases.

## Compiler and source compatibility

The first useful milestone for each language feature was a real input
that needed it. A small example made the result easier to inspect.
The original source then had to build with the feature enabled. A
successful object only moved into the normal build after the starting
tools could reproduce it.

| Example | What to compare |
| --- | --- |
| A translation unit split across several files | Ordered module list, headers, link order and the new object boundaries |
| A source-only reformat | Tokens, source locations and any uses of file or line macros. Object bytes can change when diagnostics embed those values. |
| A record passed through an ellipsis | The rounded argument slot, following argument, copied bytes and final stack pointer |
| A saved executable | File length and load segments, then the output of a real run |
| A shell type error | The diagnostic and the result of the next valid REPL expression |

See the [source guards](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FORMATTED-SOURCE-GUARDS.md),
[kernel fingerprints](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FORMATTED-KERNEL-FINGERPRINTS.md) and
[frontend profiles](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FRONTEND-INVENTORY-PROFILES.md). A fixture
that searches for an exact line of C can fail after a harmless reflow.
A token-based test still has to reject a changed operation.

## Host runtime and path handling

The hosted allocator shares free-block bookkeeping across platforms.
Windows obtains memory in regions and Linux uses the program break.
A common allocation test checks size arithmetic, failure paths and the
contents preserved by realloc. Threaded tests also check ownership of
shared allocator state. File and process adapters have separate lifetime
rules.

The same filename can be reached through two directory spellings.
For a user link the input and output parents have to resolve to the
expected physical location. A missing output is normal on the first
build. A missing input is an error. On Windows, include non-ASCII
arguments, long paths and share roots in a reproduction.

Original tests cover [heap behavior](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HOSTED-HEAP.md),
[threaded allocation](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HOSTED-HEAP-THREADS.md),
[wide file offsets](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HOSTED-WIDE-FILE-IO-NOTES.md),
[byte input](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HOSTED-BYTE-INPUT.md),
[user-link aliases](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/USER-LINK-ALIASES.md) and
[network share roots](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/OBSERVER-UNC-ROOTS.md).

## File capture and publication

A build may hold an open stream while the directory entry changes.
A file-content comparison alone misses a renamed parent. A directory
comparison alone misses an edit through an existing handle. The tests
change each separately, including between candidate validation and
installation. They check the previous output after a rejection.

The filesystem fixtures distinguish a Linux filesystem from a Windows
drive mounted under WSL. The available rename operations differ. The
Windows adapter also has to close or replace handles with incompatible
sharing modes before restoring a backup.

See the [source capture tests](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/SOURCE-OWNER-INTEGRATION.md),
[filesystem tests](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FILESYSTEM-VERIFICATION-FIXTURES.md),
[retained streams](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/NATIVE-RETAINED-STREAM-GROUP.md) and
[directory snapshots](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/NATIVE-OBSERVER-DIRECTORY-SNAPSHOT.md).

## Disk size and content

The disk tests separate the prefix, partition geometry, FAT contents
and full-image digest. A synthetic large prefix exercises offsets beyond
32 bits without requiring a multi-gigabyte guest boot. The range writer
accepts sector-aligned transfers with 512 to 65,536 bytes of scratch
space. A zero range can be represented without filling a large buffer.

The retained publisher experiments checked a previous image, a failed
stage and an independent readback. A correct candidate can still miss
a time limit during cleanup. Record the last completed phase before
changing a timeout.

See [streamed templates](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/STREAMED-DISK-TEMPLATE.md),
[bounded transfers](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/BOUNDED-DISK-RANGES.md),
[retained publication](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/RETAINED-DISK-PUBLISH.md),
[FAT16 limits](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FAT16-RESERVED-CLUSTERS.md) and
[artifact observations](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/ARTIFACT-OBSERVATIONS.md).

## What actually booted

The guest replay compared a rebuilt worker, a 200 MiB release and
a 384 MiB work disk. A four-CPU boot of the new work disk then built
and ran the user example. That final step checks whether the installed
sources, jobs and worker can be used together.

The Freedoom replay completed 7,117 ticks of demo1 and returned to the
shell. Separate runs checked USB and PS/2 mouse input, AC97 capture and
a saved game across two boots. A completed timedemo gives no guarantee
of smooth interactive playback. The keyboard FIFO repair had its own
mixed-reader test and did not establish the cause of a Doom exit problem.

[Guest engine and replay](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md),
[Freedoom results](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREEDOOM-RUNTIME.md),
[keyboard FIFO](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/KEYBOARD-FIFO-REPAIR.md) and
[game input and saves](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/DOOM-KEYBOARD-AND-HANDOFF.md)
record the hardware settings and observations.
