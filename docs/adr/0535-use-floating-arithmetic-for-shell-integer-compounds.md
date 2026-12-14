# Use floating arithmetic for shell integer compounds

When the right operand of `+=`, `-=`, `*=`, or `/=` is a `float` or
`double`, shell CupidC converts the integer destination's current value
to that floating type. It performs the operation and converts the result
back for storage. This uses the existing signed and unsigned conversions,
including for values above 2^31.

Named objects and derived addresses use the same emitter in JIT and saved
ELF builds. A pointer, index or member address is evaluated once. The
compiler rejects a const destination, remainder, bitwise and shift
operators for these mixed operands.

[Implementation and test evidence](../bootstrap/LOG.md)
