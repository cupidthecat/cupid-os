# Reject writes to const numeric objects in the shell compiler

Shell CupidC checks the destination before it emits a numeric store.
Assignments, compound assignments, increments and decrements report
an error for const integer and floating objects.

Record declarations keep each member's qualifier. Inline members and
array elements inherit the qualifier of their containing object.
A const record also prevents reassignment of its object and function
pointer members. Reading a pointer member carries the qualifier of the
object it points to. A writable record reached through that pointer
keeps its writable members.

Pointer arithmetic keeps the qualifier of the pointer operand. A cast
uses the target type's qualifier. A conditional pointer uses the
qualifiers from both pointer arms. Pointer object qualifiers such as
`int *const` and qualifiers on function return pointers need separate
type support. [ADR 0539](0539-keep-const-qualifiers-on-shell-pointers.md)
adds qualifiers on pointer objects.

[Implementation and test evidence](../bootstrap/LOG.md)
