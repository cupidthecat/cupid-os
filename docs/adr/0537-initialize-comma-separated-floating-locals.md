# Initialize comma-separated floating locals

Shell CupidC accepts several local `float` or `double` variables in one
declaration. It evaluates each initializer in order and converts the
value to the declared width before storing it. A later initializer can
read an earlier variable from the same declaration. Locals without an
initializer retain Cupid mode's zero initialization.

The scalar declaration path shares initialization and storage across the
first and later variables. A floating initializer that receives a pointer
or another non-arithmetic value reports the same type error at either
position. The change applies to shell JIT and saved ELF compilation.

[Implementation and test evidence](../bootstrap/LOG.md)
