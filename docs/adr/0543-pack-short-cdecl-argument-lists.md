# Pack short cdecl argument lists

CupidC evaluates word arguments onto its expression stack. At a call
site, it can take one or two completed arguments into ECX and EDX,
reserve the alignment gap, and push the words in cdecl order.
An unpadded single word can stay in place.

Both direct and indirect calls use the same helper. Indirect calls
read the target after the argument slots are ready. Longer word
lists use the stack-copy path. Aggregate and wide arguments use
the separate outgoing argument area.

[Implementation and test evidence](../bootstrap/LOG.md)
