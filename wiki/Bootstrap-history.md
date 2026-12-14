# Bootstrap history and decision guide

Start with the task in the first table. Each design page explains why
the system works that way. Expand **Original decisions** under a topic
to read the individual records, including rejected approaches and tests.
The numbers preserve gaps in the original sequence.

## Find a decision

| Original records | Guide | Who uses it |
| --- | --- | --- |
| 0001–0079 | [How CupidC builds an object](Compiler-design) | Compiler developers tracing tokens, types, IR and storage |
| 0080–0187 | [Porting the kernel](Porting-the-kernel) | Kernel developers working with GNU assembly, vendor code or the user ABI |
| 0188–0275 | [Runtime values and assets](Runtime-and-assets) | App authors debugging math, Doom, installed files and Windows executables |
| 0276–0351 | [Checking machine code](Checking-machine-code) | Assembly authors investigating code ranges, relocations and entry points |
| 0352–0418 | [Seeds and releases](Seed-and-release) | Maintainers rebuilding tools and checking compiler inputs |
| 0420–0479 | [Disk and ISO publication](Disk-publication) | Filesystem developers investigating staging, file identity and rollback |
| 0480–0524 | [Guest workers](Guest-workers) | Developers building projects from editable or read-only media |
| 0525–0558 | [Compiler profiles](Compiler-profiles) | Programmers checking records, callbacks, pointer types and shell execution |

## Operate the system

| Question | Wiki | Installed guide in /docs |
| --- | --- | --- |
| Which source or executable did I use? | [Build terms](Build-terms) and [source layout](Source-Layout) | 20OBJECT.ctxt |
| How do I build just one file? | [Guest projects](Rebuild-Cupid-OS) | 21PLAN.ctxt |
| How do I take edits to a new disk? | [Work disks](Work-disks) | 22DISK.ctxt |
| Can I trust an earlier build? | [Build performance](Build-performance) and [release checks](Release-checks) | 23SEED.ctxt |
| What should I keep after a failure? | [Publication recovery](Publication-recovery) | 19BUILD.ctxt |
| Why did a program fail after loading? | [Runtime behavior](Runtime-behavior) and [ELF programs](ELF-Programs) | 24ABI.ctxt |
| Where are the programs, demos and WADs? | [Installed commands](Installed-Commands), [filesystem](Filesystem) and [Doom](Doom-Runtime) | 02FILESYS.ctxt and 08CMDS.ctxt |

## How the build became self-hosting

CupidASM took ownership of boot and kernel assembly. CupidC took over
the kernel, drivers, Doom and the user examples. CupidObj and CupidLD
replaced host object packaging and linking. CupidDis checks the machine
code before image publication. CupidBuild now coordinates the checked
host and guest build steps.

The hosted Linux and Windows SDKs reached a fixed point. The guest also
rebuilt all six tools, produced a matching release disk and reproduced
its editable work disk byte for byte. [Toolchain bootstrap](Toolchain-Bootstrap)

Three milestones answer different questions. The active build graph
shows which tool produces each object. Two matching hosted generations
show that the tools can reproduce themselves. A guest rebuild also
has to save the new disk, boot it and use its tools. The last step
exercises the loader, storage and scheduler along with the compiler.

## Read the original evidence

The table links to the last revision before consolidation. Its dates,
counts and commands describe the tested revision. For a new build use
[Host builds](Host-Builds) or [Guest builds](Rebuild-Cupid-OS).

| Original material | What to look for |
| --- | --- |
| [Project terminology](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/CONTEXT.md) and [system reference](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/README-reference.md) | Earlier names, interfaces, memory maps and platform assumptions |
| [Capability matrix](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/CAPABILITY-MATRIX.md) and [migration matrix](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/MIGRATION-MATRIX.md) | When a feature first worked and when the production build used it |
| [Dependency inventory](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HOST-DEPENDENCIES.md) and [source audit](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/ACTIVE-SOURCE-AUDIT.md) | Host prerequisites, generated files and the boundaries of each build |
| [Long-file migration](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/LONG-FILE-RELEASE.md) and [formatting](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/CUPIDC-SOURCE-FORMATTING.md) | Source splits, producer checks and comparisons after reformatting |
| [Compiler engine](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md) and [guest build notes](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/GUEST-BUILDS.md) | Worker protocols, source media, full releases and exported disk comparisons |
| [Bootstrap history](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/HISTORY.md), [test log](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/LOG.md) and [evidence files](https://github.com/cupidthecat/cupid-os/tree/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/evidence) | Original failures, test outcomes, machine reports and hashes |
| [Earlier CupidC manual](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/cupidos-txt/04CUPIDC.CTXT) | Historical compiler examples and the bootstrap command sequences they exercised |

The [verification notes](Verification-notes) separate early experiments
from the build paths that shipped.
