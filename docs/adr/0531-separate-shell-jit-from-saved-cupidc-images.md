# Separate shell JIT from saved CupidC images

A saved CupidC program holds its image lease until the scheduler reaps
it. Calling `repl_eval` from that program used to request the same code
and data addresses. The shell rejected the request, and the valid REPL
expression after a type error could not run.

The physical memory manager reserves 34–43 MiB for shell CupidC JIT and
REPL execution. Code occupies the first MiB and data the next eight.
This reserves nine MiB of physical memory for a second live image.
The kernel checks the JIT and ELF buffer limits against their arenas
when it builds. Saved CupidC ELFs still load at 17–26 MiB. The loader
keeps its lease and segment bounds checks, including rejecting a saved
image that targets the JIT pages.

The shell retains its ownership, graphics and snapshot checks for
nested JIT sessions. A saved program can hold its ELF lease while the
REPL runs in the separate region.

REPL compilation runs on the caller's stack. The checked i386 build
uses 71,100 bytes for the REPL parser's fixed frame alone. The loader
gives saved shell CupidC programs the same 4 MiB stack as Terminal and
hosted shell CupidC apps. The compiler worker gets 2 MiB. Ordinary
external ELF and CupidASM use the 32 KiB default. The full double demo
checks that a saved CupidC program can recover from a rejected REPL line
and exit. [ADR 0532](0532-size-saved-cupidasm-stacks-for-repl-calls.md)
extends the stack rule to saved CupidASM.

[Implementation and test evidence](../bootstrap/LOG.md)
