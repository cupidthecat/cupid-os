# Pass C unions through i386 cdecl

## Status

Accepted on 2026-12-05.

## Decision

Use the existing structure snapshot and cdecl paths for complete C
unions. The same `LOAD`, `STORE`, call and return instructions carry
the full object bytes. The compiler keeps the union type identity
through assignment, initialization and fixed direct or indirect calls.

A union argument occupies its object size rounded up to four bytes.
The caller clears the extra bytes before copying. A union result uses
the hidden destination at `[EBP+8]`. The callee returns that address in
EAX and pops the hidden argument with `RET 4`. This matches the ABI
already used for structures. [ADR 0049](0049-cupidc-structure-values-and-cdecl-abi.md)

The complete inline layout still needs alignment of at most four bytes
and no volatile or atomic members. ADR 0526 extends the same layout to
variadic calls. [Record variadics](0526-pass-records-through-i386-variadics.md)

## Evidence

The assembly fixture passes a three-byte union to a compiled function,
then inspects the result after a direct call and an indirect callback.
It checks stack alignment and restoration, the hidden result pointer,
outgoing padding, a neighboring byte and the returned value. IR checks
cover a volatile union member and a union argument passed through an
ellipsis. Both failures leave the parsed input and output unchanged.
The fixture also checks both words of an eight-byte union. GCC and Clang
passed the same call and return checks with the padding assertion reserved
for CupidC.
