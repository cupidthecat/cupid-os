# Check integer indices in the shell compiler

The shell compiler uses one index check for array reads, writes and
updates. It applies the same check to record fields, nested rows and
scalar pointers returned by functions, methods and callbacks. A floating
or pointer index fails before the compiler emits the element access.

The check accepts integer types through 64 bits. Wide expressions keep
their result in XMM0. The compiler moves its low word to EAX before
scaling by the element size, since a valid i386 object address is 32 bits.
Each index expression runs once.

[Implementation and test evidence](../bootstrap/LOG.md)
