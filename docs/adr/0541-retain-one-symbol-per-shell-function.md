# Retain one symbol per shell function

The parser registers a function or method before parsing its body.
The symbol is already in the enclosing scope. Saving its signature and
code address there keeps earlier call sites, later calls, and callback
type checks bound to the same symbol.

Restoring the local scope keeps that symbol. A failed definition
restores the saved symbol and output positions. The compiler still
reports when the symbol table fills up.

Both shell modes compile and run fixtures with 2,200 functions or
methods. The code, data and ELF bytes for a 1,800-function fixture match
the earlier compiler. Median JIT compile time fell from 52.4 to 37.8 ms
over seven runs on WSL.

[Implementation and test evidence](../bootstrap/LOG.md)
