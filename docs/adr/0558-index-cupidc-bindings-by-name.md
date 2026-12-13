# Index CupidC bindings by name

The compiler used a reverse scan of every ordinary binding to resolve
each identifier. Large inputs replay that scan during expression and
declaration parsing. An instrumented Linux run of `kernel/lang/cupidc.cc`
also showed millions of copies from the vector of active block bindings.

Keep a per-parse hash index beside the canonical binding vector. Each
bucket links to binding indices in reverse declaration order. The
lookup checks the original index range, spelling and visibility or
linkage rules. Collisions stay in the same chain. When a prototype or
provisional enum rewinds the binding vector, restore the bucket heads
in reverse order. Publishing the vector to the translation unit still
uses its original source order.

Block-scope lookup walks the existing active index list. Read the name
first and copy the complete record only when a caller needs the match.
Keep the provisional declaration visible during its initializer.

The index takes 4 KiB of scratch space for the heads and eight bytes
per canonical binding. The tests cover colliding names, nested
shadowing, prototype scope exit and preservation of a previous object
after an invalid declaration.
