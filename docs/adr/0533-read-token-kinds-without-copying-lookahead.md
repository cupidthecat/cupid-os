# Read token kinds without copying lookahead

Shell CupidC caches the next token in the lexer. A token can hold up to
1,023 bytes of string text. The parser now reads the cached kind directly
when it only needs to distinguish operators, delimiters or keywords.
Calls that need a token's spelling or value still take a copy. Both
paths use the same cache, preserving the current token and source position
used by parser checkpoints.

With the checked compiler, the fixed frame for `cc_parse_repl_line` dropped
from 71,100 to 55,260 bytes. The frame for `cc_parse_program` dropped from
89,524 to 75,796 bytes. The lexer and parser together generate 6,314 fewer
bytes of i386 code. The shell keeps its 4 MiB runtime stack for compilation
and execution.

[Implementation and test evidence](../bootstrap/LOG.md)
