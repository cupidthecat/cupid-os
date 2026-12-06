# Convert floating values at shell integer stores

Shell CupidC truncates a floating value toward zero before storing it in
an integer. Automatic initializers and assignments to variables, fields,
array elements and dereferences share the conversion used by fixed cdecl
arguments. An indirect destination is evaluated once.

The literal reader also converts floating literals in file-scope and REPL
integer initializers and constant array lists. It checks the truncated
integer against the destination width. This catches overflow without using
the host compiler's floating-to-integer casts. The existing grammar still
limits these static floating inputs to literals with an optional sign.

[Implementation and test evidence](../bootstrap/LOG.md)
