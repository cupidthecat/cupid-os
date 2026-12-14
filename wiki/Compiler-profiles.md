# Shell and standalone CupidC

For C and assembly programmers. The file extension alone cannot tell you which compiler ran. Start with the command that produced the result.

## Read a call frame

The standalone compiler produces i386 objects. Shell cc runs code in memory,
ccc saves an ELF and the REPL keeps state. A shared spelling need not have the
same implementation. Check the [language reference](CupidC-Language-Reference)
for shell extensions.

For an ordinary standalone cdecl function with a frame pointer, the return
address is at [EBP+4]. A named three-byte record at [EBP+8] occupies four
bytes. The next integer starts at [EBP+12]. A variadic reader copies the three
payload bytes and advances four. A hidden record result moves both arguments
one more word up. The callee returns that destination in EAX and pops the
hidden slot with RET 4.

Supported structs and unions must be complete, aligned to at most four bytes
and free of volatile and atomic members for this path. A float passed through
an ellipsis becomes double. A 64-bit integer needs two words. Test callbacks
as well as direct calls.

<details>
<summary>Original decisions 0525-0530</summary>

- [0525](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0525-pass-c-unions-through-i386-cdecl.md) Pass C unions through i386 cdecl
- [0526](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0526-pass-records-through-i386-variadics.md) Pass C records through i386 variadics
- [0527](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0527-use-eight-byte-integers-in-shell-cupidc.md) Use eight-byte integers in shell CupidC
- [0528](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0528-divide-and-update-wide-integers-in-shell-cupidc.md) Divide and update wide integers in shell CupidC
- [0529](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0529-convert-wide-shell-integers-and-floating-values.md) Convert wide shell integers and floating values
- [0530](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0530-keep-wide-constants-in-shell-cupidc.md) Keep wide constants in shell CupidC

</details>

## Know which image owns the address

A saved CupidC program can call the REPL because its executable and the JIT
occupy separate ranges. A saved assembly program can also call the REPL. Both
get larger stacks because parsing runs on the caller's stack. See the [ELF
memory model](ELF-Programs#memory-model).

For shell integer compound assignment with a floating operand, evaluate the
arithmetic in the floating type and convert when writing back. Truncating the
right side first changes the result. For example, multiplying an integer 3 by
1.5 stores 4, while truncating the multiplier first would leave 3.

<details>
<summary>Original decisions 0531-0537</summary>

- [0531](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0531-separate-shell-jit-from-saved-cupidc-images.md) Separate shell JIT from saved CupidC images
- [0532](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0532-size-saved-cupidasm-stacks-for-repl-calls.md) Size saved CupidASM stacks for REPL calls
- [0533](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0533-read-token-kinds-without-copying-lookahead.md) Read token kinds without copying lookahead
- [0534](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0534-capture-the-frozen-sdk-seed-in-cupidbuild.md) Capture the frozen SDK seed in CupidBuild
- [0535](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0535-use-floating-arithmetic-for-shell-integer-compounds.md) Use floating arithmetic for shell integer compounds
- [0536](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0536-convert-floating-values-at-shell-integer-stores.md) Convert floating values at shell integer stores
- [0537](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0537-initialize-comma-separated-floating-locals.md) Initialize comma-separated floating locals

</details>

## Follow a pointer through a call

In `const int *p` the pointed-to integer is read-only through p. In `int *
const p` the pointer is fixed and the integer can still change. A callback or
method that returns a pointer must preserve the result qualifier. Subscripted
assignments and increments evaluate the index once.

An index must be an integer. The shell accepts wide integer indices and uses
the low word for i386 address arithmetic. A pointer to a halfword advances two
bytes per element. An optimization for forwarding a fixed callback call
applies only when argument order, types and return rules allow the original
stack slots to be reused.

<details>
<summary>Original decisions 0538-0548</summary>

- [0538](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0538-reject-writes-to-const-numeric-objects.md) Reject writes to const numeric objects in the shell compiler
- [0539](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0539-keep-const-qualifiers-on-shell-pointers.md) Keep const qualifiers on shell pointers
- [0540](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0540-keep-const-qualifiers-on-shell-call-results.md) Keep const qualifiers on shell call results
- [0541](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0541-retain-one-symbol-per-shell-function.md) Retain one symbol per shell function
- [0542](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0542-forward-fixed-cdecl-calls-through-table-members.md) Forward fixed cdecl calls through table members
- [0543](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0543-pack-short-cdecl-argument-lists.md) Pack short cdecl argument lists
- [0544](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0544-store-through-indexed-shell-call-results.md) Store through indexed shell call results
- [0545](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0545-mutate-indexed-shell-call-results.md) Mutate indexed shell call results
- [0546](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0546-capture-hosted-sdk-inputs-from-the-checkout.md) Capture hosted SDK inputs from the checkout
- [0547](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0547-check-integer-indices-in-the-shell-compiler.md) Check integer indices in the shell compiler
- [0548](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0548-scale-named-halfword-pointer-stores.md) Scale named halfword pointer stores

</details>

## Check initialization and saved programs

Nested array lists preserve row boundaries. A missing element starts at zero.
A character row initialized from text also needs room for the terminator if
code will read it as a string. Named bit-field initialization in the rebuilt
standalone compiler uses a masked store through the containing record. The
checked seed predates that change. Narrow storage units remain a limitation.

Checking the ELF magic missed a truncated Browser data segment. The shell
corpus now checks entry, permissions, segment extents and file length. RAMFS
allows 10 MiB per file. A correct length still cannot establish that every
byte matches. For that use an independent byte comparison.

<details>
<summary>Original decisions 0550-0554</summary>

- [0550](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0550-initialize-automatic-arithmetic-arrays.md) Initialize automatic arithmetic arrays
- [0551](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0551-initialize-shell-array-rows.md) Initialize shell array rows and short-circuit scalar expressions
- [0552](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0552-build-guest-tools-without-python.md) Build the guest tools without Python
- [0553](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0553-check-complete-shell-executables.md) Check the full extent of saved shell executables
- [0554](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0554-initialize-automatic-bit-fields.md) Initialize automatic bit-fields through the containing record

</details>

## What changes after a rebuild

A source change can affect the guest compiler and rebuilt SDK while the
installed seed still behaves as before. Record which executable ran. On a
host, a local receipt lets the driver verify an unchanged product. An explicit
release run builds afresh.

Name lookup in the rebuilt compiler uses a hash index while the canonical
vector preserves declaration order. Lookup follows recent declarations first,
checks spelling after a collision and restores bucket heads when a provisional
scope disappears. Try a shadowed name and a prototype-local name when testing
changes to this code.

<details>
<summary>Original decisions 0555-0558</summary>

- [0555](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0555-build-the-host-driver-with-the-checked-seed.md) Build the first host driver with the checked seed
- [0556](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0556-check-object-bytes-before-reuse.md) Check object bytes before reuse
- [0557](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0557-verify-local-build-products.md) Verify local build products before skipping their recipes
- [0558](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0558-index-cupidc-bindings-by-name.md) Index CupidC bindings by name

</details>

[Decision guide](Bootstrap-history)
