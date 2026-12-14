# When a booted system behaves differently

A successful build checks files. Use these symptoms to choose a runtime
test and to find the kernel component involved.

## Why a save needs free space

HomeFS looks like a directory tree under `/home`. FAT16 stores that
tree in `HOMEFS.SYS`. A normal save counts the serialized bytes and
records parent indices. It streams the HFS1 header, node records, names
and data into a new FAT chain. The old chain stays live during the copy.

1. Reserve clusters and write the new data. The allocator scans one FAT
   sector at a time, resumes after the last allocation for that file
   and wraps once. Cluster `0xffef` is the highest possible usable number.
   The represented volume can end earlier.
2. Flush the data before publishing the directory entry. A failed
   data write or sync releases the unpublished chain.
3. Flush the directory update before releasing the previous chain.

That order explains why replacing a file can run out of space even
when the final file would fit. It also explains why a periodic cache
flush cannot substitute for the sync at publication.

Small HomeFS files use contiguous storage. Above 64 KiB the filesystem
uses 64 KiB blocks. Growth reserves the needed blocks before changing
the file. A sparse record can have a short backed prefix and a much
larger logical length. The rest reads as zeros. The [work disk
exporter](Work-disks) restores that length.

## A program runs once, then fails to load

Fixed-address programs lease their load ranges. A worker owns its
scratch allocations until it releases them or the scheduler reaps it.
After a forced exit, wait for CPU detachment and cleanup. A second
load into a busy range can fail even with plenty of free memory.
Compare the entry and segments against the [ELF memory model](ELF-Programs#memory-model).

For a truncated saved shell program, check the end of the last
file-backed segment against the actual file length. Reading the first
20 bytes once let a truncated Browser executable pass. RAMFS now allows
10 MiB per file. File length alone still misses changes within a segment.

## A desktop test fails only with several CPUs

The desktop and fullscreen programs share the graphics target, clip,
blend settings and back buffer. A fullscreen request prevents a new
desktop writer from starting. It waits for the current writer to finish.
That writer may re-enter to finish a nested presentation.

The final fullscreen release restores the main presentation state.
Killing a process while it waits cancels its request. Resetting the
desktop's graphics state at that point would damage another writer's
frame. A failing pixel read can therefore mean another frame painted
over it. Repeat the test with [SMP](SMP) enabled.

## A device reconnects or misses input

[USB](USB) keeps port work until the core has reconciled the hardware.
A failed item rotates behind its peers and backs off from 10 ms to one
second. A hub generation distinguishes a reused slot from its previous
occupant. Reconnection removes the old device tree before enumeration.
An ambiguous address assignment can reserve that address until a reset
or disconnect makes reuse safe.

EHCI allows 10 ms for the ordinary asynchronous stop. The fallback
controller halt gets up to 100 ms. Elapsed time alone cannot prove
that the controller has stopped accessing memory.

The keyboard event and scancode readers share a 255-event FIFO.
Overflow drops the oldest event. An empty scancode read returns zero
and leaves COM1 alone. For missed input during a guest replay, wait for
USB readiness and command completion before sending the next line.

## Doom reaches a frame but hangs during playback

The music producer measures free space when a pump call starts. It
fills only complete 512-frame chunks in a 4,096-frame ring. Space
the interrupt consumer frees during synthesis belongs to the next
call. Recomputing free space after every chunk once let the loop run
indefinitely inside a clock query.

Check [WAD selection and saves](Doom-Runtime), the timedemo, interactive
input and audio separately. Reaching game ticks does not prove that
a frame finished, sound reached the output or a saved game survived
a second boot.

## A fatal log contains fragments

Normal serial messages coordinate record ownership. Emergency output
can bypass that wait so a stopped owner cannot hold up the reporter.
It still waits for UART readiness and can interleave with another CPU.
Keep the raw serial log. See [Debugging](Debugging#serial-record-ownership).
