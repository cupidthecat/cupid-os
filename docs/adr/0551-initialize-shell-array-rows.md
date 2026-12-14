# Initialize shell array rows and short-circuit scalar expressions

One declaration path now computes the checked byte strides and storage
for automatic, block-static, global and REPL arrays. Each explicit list
fills the next aligned subarray. Flat entries advance one scalar at a
time. A short list clears the rest of its own row before the next row
starts. The parser stops descending at a scalar, even if several
dimensions have the same byte stride.

An omitted outer bound needs a size before the compiler can reserve a
frame slot or a data range. The compiler walks the list once with a lexer
checkpoint, counting rows without emitting code. It skips commas inside
calls and subscripts. It restores the checkpoint and emits each expression
once. Explicit bounds need only the emission pass.

Static lists use scalar constant conversion, including floating literals.
Automatic strings copy the decoded bytes on each execution. A fixed row
may omit the final zero. A string followed by a subscript can still start
an arithmetic expression.

A wide element used directly in a logical expression exposed a second
problem. The integer emitter evaluated both operands and the wide emitter
rejected the operator. The parser now branches after testing the left
operand. Both paths use the selected comparison flags to produce zero or
one. The compiler still checks the type of a skipped expression.

The list grammar covers arithmetic elements through rank three.
Designators, array aliases with inferred bounds and record element
initializers remain outside this path. The hosted compiler and checked
seeds are unchanged.

[Tests and build results](../bootstrap/LOG.md)
