# Pass C records through i386 variadics

## Decision

CupidC passes supported structures and unions through `...` and through
calls without a prototype. The packed IR argument slice retains each
record type. The i386 caller copies the full object into a four-byte-rounded
stack slot and clears bytes added by rounding.

`__builtin_va_arg` copies exactly the object size into a frame snapshot.
The cursor advances by the rounded slot size. A three-byte structure
therefore occupies four stack bytes. `va_start` uses the same parameter
layout as ordinary calls, including a hidden result slot and any named
record arguments. [Scalar variadics](0055-cupidc-scalar-variadic-callees.md)

The fixed-call limits still apply. The inline record layout needs alignment
of at most four bytes and no volatile or atomic members. An incomplete
record type in `va_arg` receives a frontend diagnostic. The builtin is
available in GNU C mode. [Fixed record calls](0525-pass-c-unions-through-i386-cdecl.md)

## Verification

An assembly caller checks the three-byte named and unnamed arguments,
a following integer and both words of an eight-byte union. It also checks
the hidden result pointer and stack cleanup. Assembly callees inspect
CupidC's direct, indirect and unprototyped calls. The C callee checks
that `va_copy` preserves an independent cursor.

The IR contracts check that a volatile member rejects both passage and
retrieval without changing the submitted unit or publishing IR.
