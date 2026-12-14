# Forward fixed cdecl calls through table members

A wrapper that passes each argument directly to a callback in the same
order can reuse its incoming cdecl argument slots and return address.
CupidC reads the file-scope table pointer and jumps through the member.
The callback still sees the current table and runs on every call.

The compiler checks the complete emitted body, the fixed prototypes,
argument order and the absolute relocation. The wrapper and callback
use the same result type and word-sized arguments. Reordered arguments,
volatile parameter reads and narrow values keep the ordinary call
sequence. The shared x86 encoder writes both replacement instructions
and CupidC attaches the table relocation to the new load.

The return check follows the call value into the return instruction.
The two compatible pointer types can have different graph indices.

[Implementation and test evidence](../bootstrap/LOG.md)
