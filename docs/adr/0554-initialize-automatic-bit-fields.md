# Initialize automatic bit-fields through the containing record

The frontend accepted a named bit-field in an automatic initializer,
but IR lowering rejected it. The object writer also expected every
bit-field initializer to be a static integer or zero.

A bit-field has no address. Lowering now stops at the containing record,
evaluates the expression once and uses the same masked store as an
assignment. It discards the result. The initial zero-fill still covers
omitted fields and array entries. The writer accepts an expression in
the initializer tree and still requires constants for static data.

The first nested test failed on the clause after a compound literal.
The literal reused the outer array's selector. Each list now saves and
restores its own slot so subsequent fields go to the right record.

This covers named integer fields with four-byte storage units. Narrow
units get a diagnostic. Automatic aggregates containing volatile or
atomic fields still need a separate initialization strategy.

The callback test checks signed extraction, unsigned truncation, a
partial array, promotion of a float to double and a trailing 64-bit
argument. An assembly callee checks each stack slot and call alignment.

[Build and runtime results](../bootstrap/LOG.md)
