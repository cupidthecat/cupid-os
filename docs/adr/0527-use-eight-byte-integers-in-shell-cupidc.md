# Use eight-byte integers in shell CupidC

## Decision

Shell `cc` and `ccc` use signed and unsigned eight-byte types for `long
long`, `I64`, `U64` and the corresponding `int64_t` and `uint64_t`
spellings. Objects align to four bytes. Decimal and hexadecimal literals
keep both words, and `LL` and `ULL` request wide integer types directly.

The private expression emitter keeps the payload in the low 64 bits of
XMM0. That leaves EAX available to hold an evaluated object address.
Loads and stores use the same unaligned eight-byte moves as the shell's
`double` transport. Integer operators use SSE2 integer instructions or
compare the two words. The cdecl boundary passes eight consecutive
stack bytes and returns the low word in EAX and the high word in EDX.

The same path handles named and indirect calls, comparisons, scalar
conditions, and casts between integer widths. Conditional expressions
widen only the selected arm. A right shift takes signedness from its left
operand, and an unsigned word widens to a signed wide value without
sign-extension.

Wide division, remainder, compound assignments and increment or decrement
still need support. The private evaluator for array bounds and enumerators
still expects a word-sized constant. Floating conversions involving a
wide integer remain open.
[ADR 0528](0528-divide-and-update-wide-integers-in-shell-cupidc.md) adds division and updates.

## Verification

The first host run found four-byte objects and rejected a hexadecimal
literal with a nonzero high word. The final contracts cover wide object
layouts, adjacent record fields, array stride, carry, cross products,
signed shifts, fixed and indirect calls, and both conditional arms.
Overflow and invalid suffixes receive diagnostics. The embedded
`feature24_widetypes` command checks the same storage and call path
through JIT and saved ELF execution.
