# Convert wide shell integers and floating values

## Decision

Shell JIT and AOT convert `I64` and `U64` to and from `float` and `double`.
Casts, initialization, assignment, fixed arguments, and returns use the
same conversion. Arithmetic, comparisons, conditional expressions and
arithmetic compound assignments use the floating operand's width. Only
the selected conditional arm runs. A compound assignment evaluates its
destination once and converts the computed result for storage.

`FILD` loads the integer exactly. For an unsigned value with bit 63 set,
CupidC adds 2^64 in extended precision. The final store rounds directly
to binary32 or binary64. For floating-to-integer conversion, the upper
unsigned half subtracts 2^63 before signed `FISTP` and restores bit 63
afterward. `FISTP` uses truncate mode. Both sequences restore the caller's
x87 control word and balance the x87 and integer stacks.

File-scope numeric literals use a target bit calculation. Integer input
rounds to nearest even at the destination width. Floating input discards
the fractional bits and receives a diagnostic if the resulting value is
out of range. C leaves out-of-range runtime conversions undefined.

The SIMD constructors also use the scalar conversion for each lane.
The word-sized evaluator for array bounds and enumerators still needs
wide values. General file-scope constant expressions are separate work.

## Verification

The native execution contracts run JIT and saved ELF fixtures for both
directions, exact halfway payloads, floating compound assignments, lazy
conditional arms, SIMD construction, and file-scope literals. The rejects
cover invalid casts, `%=` with a floating operand, and out-of-range
initializers. The parser accepts a valid unit after a failed initializer.
The embedded `feature24_widetypes` demo uses the new conversions in both
execution modes.
