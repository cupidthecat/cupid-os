# Scale named halfword pointer stores

The shell compiler uses the pointed-to type's size for indexed stores and
updates through a named pointer. Both signed and unsigned halfword
pointers step two bytes per index. A fixed array keeps its
recorded row stride. Both paths use the same scaling emitter as indexed
call results and record members.

JIT and saved ELF execution use the same address calculation. The
existing const-pointee check still applies after computing the address.
[Implementation and test evidence](../bootstrap/LOG.md)
