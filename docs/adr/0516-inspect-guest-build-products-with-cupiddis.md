# Inspect guest build products with CupidDis

The self-host plan links a standalone CupidDis from the shared inspector
and the guest file adapter. CupidBuild exposes the same operation as a
`disassemble` step. Both read an absolute input path, a report path under
`/home` or `/tmp` and an optional format line. ELF32 is the default.
The inspector also accepts PE32 images in the CupidLD profile and flat
16- and 32-bit inputs at base zero.

The worker buffers the complete report before the file adapter saves it.
It rejects the input path and reserved temporary paths as destinations.
A failed inspection or write preserves the previous report. Jobs can read
up to 16 MiB and write up to 16 MiB of report text. The toolchain job also
bounds its arena.

The guest job exposes a fixed report for each format. Host-only options
such as raw range maps and report view selection have no guest job syntax.
