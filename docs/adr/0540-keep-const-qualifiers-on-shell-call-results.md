# Keep const qualifiers on shell call results

Direct calls, callbacks and class methods keep the qualifiers of the
objects they return pointers to. A call produces a pointer value, so a
qualifier on the returned pointer itself drops from the expression.

Function declarations and callback signatures compare the retained
result qualifiers. Returning a pointer to const data through a mutable
result requires an explicit cast. Returning a mutable address through
a const result is allowed. The rule applies to the immediate target.
Deeper pointer conversions still need complete pointer type information.

Both shell modes diagnose an assignment through `*read()` when `read`
returns `const int *`. Reading via `read()[0]` works. A subscript after a
call still needs a statement path that can use it as a store destination.

[Implementation and test evidence](../bootstrap/LOG.md)
