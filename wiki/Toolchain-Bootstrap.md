# Toolchain bootstrap

The checked seed starts a build on Linux or Windows. It contains CupidC,
CupidASM, CupidLD, CupidObj, CupidDis, and CupidBuild.

## Rebuild from checked seeds

Use [Host builds](Host-Builds) for the Linux and Windows commands and
SDK setup. Each hosted generation builds the next. A fixed point
requires the checked artifacts in stages three and four to match byte
for byte on the same host. The source inventory records the inputs
and their hashes.

On the editable work disk, run the plan under
`/home/project/bootstrap/guest/selfhost` with `exec /disk/b`.
The resulting tools can rebuild the OS and prepare its next work disk.
See [Rebuild Cupid OS](Rebuild-Cupid-OS).

## Check a change

1. Run `make verify-bootstrap-seed` to check both manifests and the
   installed tools.
2. Run `make check-bootstrap-audit` after changing build rules. The
   audit checks ownership, compile inputs and SDK link order.
3. Build the release and boot it if a change affects code generation,
   the ABI, or disk layout. Use a private copy for runtime checks.

The OS and separate user build use checked Cupid tools. GNU Make
schedules those jobs on a host. Python packages the editable disk
and runs independent checks. GCC and NASM are comparison tools.
See [CupidBuild](CupidBuild) for input capture and output checks and
[Bootstrap history](Bootstrap-history) for the original test evidence.
