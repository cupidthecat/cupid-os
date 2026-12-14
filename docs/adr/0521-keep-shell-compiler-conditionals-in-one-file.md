# Keep shell compiler conditionals in one file

Shell CupidC records the conditional depth when it enters a source file.
A header can read and define macros that affect the rest of the translation
unit. It can open its own groups, and their depth counts toward the existing
nesting limit. Each group ends before the file that opened it returns.

Previously, a header could switch the active branch in its caller. A caller
could also supply a header's missing `#endif`. Both JIT and AOT now reject
these cases before parsing the program. The preprocessor also rejects a
second `#else`, checks that `#ifdef` and `#ifndef` have one macro name,
and requires empty operands for `#else` and `#endif`.

An active `#include` takes one nonempty quoted path. The resolver checks the
length of the joined path before opening it. Empty headers are valid.
The once-file lookup starts with an empty count and reads only paths
written by this invocation, so startup can skip clearing the backing table.

The shared compiler already keeps file-local conditionals in its token tape.
This change brings the shell compiler's existing directives in line with
that behavior. Full shared-preprocessor adoption remains open.
