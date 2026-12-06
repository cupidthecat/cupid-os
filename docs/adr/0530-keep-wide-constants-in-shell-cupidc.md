# Keep wide constants in shell CupidC

Shell CupidC narrows a constant when its consumer needs a smaller type.
The evaluator carries signed and unsigned 32- and 64-bit values through
integer operators, casts and conditional expressions. It checks signed
overflow, invalid shifts and division by zero. The unselected branch of
a conditional or short-circuit expression is still parsed.

Array bounds must fit the supported object size. Enumerators keep the
type of their explicit expression, and an implicit enumerator advances
at that width. Static integer lists write the declared element width.
File-scope and persistent shell scalar initializers convert integer
values directly to their target bytes, including binary32 and binary64.

The shell compiler emits each switch body once in source order. The
entry jump carries the evaluated selector to the dispatch after the
body. Dispatch compares the complete promoted value and branches back
to the matching label. The body can fall through to the next label,
leave the switch, or continue an enclosing loop. Duplicate case values
are rejected after conversion to the selector type. Duplicate defaults
also get a diagnostic.

The compiler caller allocates the temporary case table. The parser
releases it when the switch closes or reports an error. The first
implementation included the kernel heap header directly. The installed
seed rejected that header because it was outside the parser's checked
include profile.

The constant parser covers integer expressions. Existing single-literal
floating initializers keep their path. Flat lists use the existing
aggregate layout and zero omitted elements.

[Implementation and test evidence](../bootstrap/LOG.md)
