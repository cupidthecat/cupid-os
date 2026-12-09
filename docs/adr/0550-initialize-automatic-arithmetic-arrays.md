# Initialize automatic arithmetic arrays

Shell CupidC accepts a flat brace list for a fixed, one-dimensional
automatic array of arithmetic scalars. Each expression runs once, in
list order, when execution reaches the declaration. The compiler applies
the scalar initializer conversion and stores at the element's width.
The declaration then clears the omitted elements with a counted byte
store. It preserves EDI across that store.

The list accepts a trailing comma and reports excess elements. An array
typedef supplies its declared bound. The element qualifiers still apply
to later stores. This path covers JIT and saved ELF execution.

Multidimensional lists, inferred bounds, and aggregate elements remain
separate work. Static arrays still use the constant initializer parser.
[Implementation and test evidence](../bootstrap/LOG.md)
