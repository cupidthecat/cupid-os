# Mutate indexed shell call results

The shell compiler accepts plain assignment, compound assignment and
postfix updates through indexed scalar pointers returned by functions,
methods, callback fields and callback arrays. It uses the existing typed
cdecl call and evaluates the receiver or callback slot, the call and the
result index once. The element type supplies the stride and store width.

The result index must be a word-sized integer. The call retains the
target's const qualifier, so a store or update through a pointer to
const data fails. A declared field takes precedence over method syntax.

[Named call result stores](0544-store-through-indexed-shell-call-results.md)
