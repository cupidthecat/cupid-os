# ADR 0513: Use .cc for retained C sources

The normal build already uses `.cc` for every C translation unit.
Use the same suffix for the seventeen remaining C files. Their existing
audit roles carry forward, including the optional host tests.

Move the seven historical copies to `bin/legacy/` so the top-level
`bin/*.cc` install glob still selects only the current programs. Keep the
three superseded implementations and the unlinked runtime draft at their
existing locations with the new suffix. Keep the archived source text,
including the original include spellings.

Select C explicitly when compiling the five hosted kernel and USB
fixtures and the ELF32 oracle. The complete build audit requires ownership
evidence for active `.cc` files and records the renamed sources outside
the supported graph. ADRs 0284 and 0291 describe those checks.
