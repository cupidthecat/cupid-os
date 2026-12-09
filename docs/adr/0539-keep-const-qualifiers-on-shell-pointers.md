# Keep const qualifiers on shell pointers

Shell CupidC records `const` at the level where it appears. A pointer
declarator adds a level, and dereference or indexing selects the next
level. A typedef keeps the qualifiers of its declared type. Const
records qualify their members, including pointer slots. The qualifier
on a pointer controls stores to that slot. The pointed-to type
controls stores through it.

The same rule covers automatic, static, and file-scope pointers,
parameters, array elements, and callback slots. The shell can call a
const callback. Array decay carries the element qualifiers, and pointer
arithmetic, casts, and conditional expressions carry the qualifiers
for the resulting referent.

The shell still needs to check implicit pointer conversions outside
returns. Additional pointer depths share a generic pointer type.

[Implementation and test evidence](../bootstrap/LOG.md)
[Pointer result qualifiers](0540-keep-const-qualifiers-on-shell-call-results.md)
