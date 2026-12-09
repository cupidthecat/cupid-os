# Store through indexed shell call results

Shell CupidC accepts plain and compound assignments such as
`buffer()[index] = value` and `callback()[index] += value` when a named
function or callable variable returns a represented scalar pointer.
The compiler evaluates the call and index once, scales by the pointed-to
type and uses the existing indirect store. Const qualification stays on
the element, and the index needs a represented integer that fits in one
i386 word.

The cases run in both the JIT and saved ELF modes. They exercise byte,
halfword, wide integer and double stores, including a compound store
through a typed callback. They also check diagnostics for const targets,
nonpointer results and floating indices.

[Earlier pointer-result rules](0540-keep-const-qualifiers-on-shell-call-results.md)
