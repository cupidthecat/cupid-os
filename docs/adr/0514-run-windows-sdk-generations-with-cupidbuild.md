# ADR 0514: Run Windows SDK generations with CupidBuild

The long-path Windows SDK profile gives CupidBuild the same compiler,
assembler, linker and disassembler jobs that Python used to run. The first
generation uses the installed scheduler when the seed carries `CUPWIN1`.
An older seed can start stage two through Python. The next two stages
require the preceding stage's CupidBuild.

The request records job inputs, outputs and PE imports. CupidBuild checks
the reviewed job table and all four producer hashes before it launches a
tool. It assembles each command line from the records. Every object passes
the preceding CupidDis code-anchor checks before the next phase. A linked
PE must also match its entry point and import list. A malformed CupidC
image stops the build before peer compilation. Python independently
checks the resulting object inventory and PE imports.

Keep process launch and capture on one thread. The hosted runtime supports
threaded allocation, but the process and file adapters have additional
shared state. CupidBuild can still keep two compilers running. It polls
their retained handles, enforces each deadline, and reaps the remaining
children when a phase fails.

The Windows clock bridge belongs to this SDK profile. It adds the
`GetTickCount64` and `Sleep` imports to CupidBuild. Older seed profiles
retain their own import lists. Linux continues to use `CUPGEN1`.
