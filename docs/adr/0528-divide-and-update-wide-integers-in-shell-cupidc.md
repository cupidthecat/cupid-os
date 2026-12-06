# Divide and update wide integers in shell CupidC

## Decision

The shell JIT and AOT emit the same wide division for `/`, `%`, `/=`
and `%=`. Signed operands become unsigned magnitudes before division.
The quotient takes the combined sign and the remainder takes the dividend's
sign, so signed division truncates toward zero. Division by zero and
signed overflow have no defined result.

A divisor that fits one word takes two hardware `DIV` instructions. A
larger divisor already exceeds the leading word of the dividend, so the
restoring loop uses that word as its starting remainder. It needs only
32 rounds. The divider balances its stack use and restores EBX and ESI
before returning the selected value to the expression lane.

Compound assignment uses the ordinary wide operators, applies the usual
integer conversions, and then narrows to the declared object width if
needed. Shift signedness comes from the promoted left operand. The emitter
evaluates a derived address once and keeps it across the calculation.
Prefix updates return the stored value. Postfix updates keep the original
eight bytes while the new value is stored.

Class methods use the same EDX:EAX return path as ordinary CupidC
functions. The shell expression emitter moves both result words into its
wide value lane after the call.

## Verification

Native host tests compare 64 defined divisions with independently computed
quotients and remainders. Other tests cover exact postfix values, all ten
compound operators, narrowed stores, single evaluation of array indices
and pointer expressions, class methods, and rejected const destinations.
The embedded wide-integer demo checks division, remainder, updates, and
a class method in JIT and saved ELF execution.

The private constant evaluator for array bounds and enumerators still
expects a word-sized value.
[ADR 0529](0529-convert-wide-shell-integers-and-floating-values.md) adds
conversions between wide integers and floating values.
