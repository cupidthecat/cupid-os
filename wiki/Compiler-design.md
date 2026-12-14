# How CupidC builds an object

For compiler contributors. Follow a declaration from its source file to a machine instruction. For programs you can run from Terminal, see [Shell and standalone CupidC](Compiler-profiles).

## Why the tools exchange objects

The host has to build components in stages. ELF32 lets an assembly stub call a
C function before either side knows its final address. Both producers describe
sections, symbols and relocations. One writer chooses offsets, string tables
and padding. A reader can reject a malformed object before a linker starts
placing it.

[CTool](CTool) gives each operation a job with an allocator, file adapter and
diagnostics. The result borrows job memory. Copy anything that has to survive
job close. The assembler returns one artifact for one operation. The
disassembler builds a typed report so validation and text output use the same
decode. The shared x86 tables describe encodings in both directions.

<details>
<summary>Original decisions 0001-0011</summary>

- [0001](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0001-host-runnable-bootstrap-tools.md) Run the canonical bootstrap tools on Windows and Linux
- [0002](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0002-elf32-relocatable-object-model.md) Use ELF32 relocatable objects as the toolchain interchange
- [0003](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0003-typed-ast-linear-ir-language-modes.md) Share a typed AST and linear IR across two language modes
- [0004](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0004-deterministic-bootstrap-seeds.md) Bootstrap from checked-in deterministic seeds to a fixed point
- [0005](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0005-cupiddis-scope.md) Bound CupidDis to the Cupid OS machine-code domain
- [0006](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0006-job-owned-toolchain-core.md) Put deterministic tool state behind a job-owned core
- [0007](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0007-shared-x86-instruction-model.md) Use one typed x86 instruction seam and one private form catalogue
- [0008](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0008-typed-cupiddis-inspection-report.md) Keep CupidDis inspection typed and rendering streaming
- [0009](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0009-one-operation-cupidasm-artifacts.md) Keep CupidASM behind one artifact-producing operation
- [0010](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0010-one-shot-cupidld-cupidobj.md) Keep CupidLD and CupidObj behind one-shot final-artifact operations
- [0011](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0011-exclusive-external-executable-arena.md) Lease one permanently reserved arena for fixed external executables

</details>

## Where names acquire types

The preprocessor applies macro actions in order, then forced headers, then the
main source. It hands the parser immutable tokens with locations. A
declaration refers to a type by index. The i386 layout rules apply even on a
64-bit build host.

The first declaration and the eventual definition can come from different
places. A binding records identity and visibility. A definition supplies
storage and an initializer. File data can carry a relocation for an address
whose final value belongs to the linker. The frontend never needs a section
offset to check a type.

<details>
<summary>Original decisions 0012-0015</summary>

- [0012](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0012-typed-cupidc-preprocessing-tape.md) Keep CupidC preprocessing behind one typed token-tape operation
- [0013](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0013-immutable-indexed-i386-type-layout.md) Keep CupidC type layout behind one immutable indexed operation
- [0014](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0014-typed-tape-declaration-frontend.md) Build CupidC declarations directly from the typed preprocessing tape
- [0015](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0015-cupidc-static-object-emission.md) Emit CupidC static objects through the shared ELF32 writer

</details>

## Addresses, values and side effects

The typed syntax tree answers what an expression means. Linear intermediate
representation (IR) spells out the operations the emitter must perform. For an
assignment through a pointer, compute the address once, convert the value to
the destination type, store it and retain the value if the enclosing
expression needs it.

A bit-field occupies part of its containing unit. Reads mask and extend the
field. Writes merge the converted bits with the neighboring fields. A logical
AND or OR needs a branch so a skipped operand cannot change memory or call a
function.

<details>
<summary>Original decisions 0016-0030</summary>

- [0016](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0016-cupidc-linear-ir-leaf-emission.md) Lower CupidC leaf functions through typed linear IR
- [0017](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0017-cupidc-direct-call-lowering.md) Lower fixed direct calls through CupidC linear IR
- [0018](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0018-cupidc-automatic-local-storage.md) Lower automatic 32-bit integer locals into fixed EBP slots
- [0019](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0019-cupidc-file-object-loads.md) Lower linked file-object loads through CupidC IR
- [0020](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0020-cupidc-value-preserving-assignment.md) Preserve plain assignment values in CupidC IR
- [0021](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0021-cupidc-direct-member-addresses.md) Lower direct record-member addresses through CupidC IR
- [0022](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0022-cupidc-bit-field-loads.md) Lower four-byte bit-field reads through CupidC IR
- [0023](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0023-cupidc-short-circuit-integer-logic.md) Lower short-circuit integer logic through CupidC IR
- [0024](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0024-cupidc-integer-division-and-remainder.md) Lower 32-bit integer division and remainder through CupidC IR
- [0025](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0025-cupidc-less-than-comparisons.md) Lower 32-bit less-than comparisons through CupidC IR
- [0026](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0026-cupidc-integer-shifts-and-bitwise-or.md) Lower 32-bit integer shifts and bitwise OR through CupidC IR
- [0027](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0027-cupidc-bitwise-xor.md) Lower 32-bit bitwise XOR through CupidC IR
- [0028](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0028-cupidc-bitwise-complement.md) Lower 32-bit bitwise complement through CupidC IR
- [0029](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0029-cupidc-integer-unary-operators.md) Lower 32-bit integer unary operators through CupidC IR
- [0030](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0030-cupidc-four-byte-integer-casts.md) Lower four-byte integer casts through CupidC IR

</details>

## Branches and scopes

A loop has different destinations for break and continue. In a counted loop,
continue runs the update before the test. A switch inside that loop owns its
break, while continue still belongs to the loop. Labels have function scope,
so a forward goto can refer to a label in a later block.

Object pointers carry an element type for indexing, pointer differences and
updates. Function pointers retain the signature used to lay out arguments. For
a narrow post-increment, save the original value, perform the arithmetic at
the promoted width and narrow the store.

<details>
<summary>Original decisions 0031-0047</summary>

- [0031](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0031-cupidc-structured-selection.md) Lower structured selection through CupidC IR
- [0032](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0032-cupidc-pretest-while-loops.md) Lower pre-test while loops through CupidC IR
- [0033](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0033-cupidc-posttest-do-loops.md) Lower post-test do loops through CupidC IR
- [0034](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0034-cupidc-counted-for-loops.md) Lower counted for loops through CupidC IR
- [0035](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0035-cupidc-loop-control.md) Resolve loop control through CupidC IR
- [0036](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0036-cupidc-lexical-block-declarations.md) Lower lexical block declarations through CupidC IR
- [0037](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0037-cupidc-direct-labels-and-goto.md) Lower direct labels and goto through CupidC IR
- [0038](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0038-cupidc-switch-lowering.md) Lower C switch statements through CupidC IR
- [0039](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0039-cupidc-integer-mutation-lowering.md) Lower integer compound assignments and updates through CupidC IR
- [0040](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0040-cupidc-object-pointer-values.md) Lower object-pointer values through CupidC IR
- [0041](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0041-cupidc-object-pointer-comparisons-and-conditions.md) Lower object-pointer comparisons and conditions through CupidC
- [0042](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0042-cupidc-pointer-arithmetic-and-array-decay.md) Lower pointer arithmetic and array decay through CupidC
- [0043](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0043-cupidc-function-pointer-values-and-indirect-calls.md) Represent function pointers and fixed indirect calls in CupidC
- [0044](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0044-cupidc-fixed-automatic-object-storage.md) Allocate fixed automatic objects in hosted CupidC
- [0045](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0045-cupidc-narrow-integer-values.md) Represent narrow integer values in hosted CupidC
- [0046](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0046-cupidc-narrow-integer-mutation.md) Lower narrow integer mutation in hosted CupidC
- [0047](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0047-cupidc-casts-to-void.md) Lower explicit casts to void in hosted CupidC

</details>

## Storage and calls

An automatic aggregate needs space in the current frame. A block static keeps
its bytes across calls even though its name goes out of scope. A block extern
can refer to a definition outside that block. A typedef, tag and enumerator
have their own visibility rules. Putting all of these into one global name
table would change shadowing.

The emitter aligns the stack at a call even when an outer expression has live
values. A record result adds a hidden pointer. Prototypes control conversions
and variadic arguments use default promotions. See [i386
calls](Compiler-profiles#read-a-call-frame) for a worked example.

<details>
<summary>Original decisions 0048-0062</summary>

- [0048](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0048-cupidc-automatic-aggregate-initialization.md) Lower automatic aggregate initializer lists in hosted CupidC
- [0049](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0049-cupidc-structure-values-and-cdecl-abi.md) Carry structure values through CupidC IR and i386 cdecl
- [0050](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0050-cupidc-sixteen-byte-call-alignment.md) Align hosted CupidC i386 call sites to sixteen bytes
- [0051](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0051-cupidc-block-scope-static-object-emission.md) Emit block-static objects in hosted CupidC
- [0052](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0052-cupidc-block-scope-compound-literals.md) Lower block-scope compound literals in hosted CupidC
- [0053](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0053-cupidc-runtime-narrow-strings.md) Lower runtime narrow strings in hosted CupidC
- [0054](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0054-cupidc-scalar-variadic-calls.md) Lower scalar variadic calls through hosted CupidC
- [0055](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0055-cupidc-scalar-variadic-callees.md) Lower scalar variadic callees through hosted CupidC
- [0056](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0056-cupidc-empty-identifier-list-functions.md) Lower empty identifier-list functions through hosted CupidC
- [0057](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0057-cupidc-block-scope-record-tags.md) Keep block-scope record tags lexical in hosted CupidC
- [0058](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0058-cupidc-block-scope-extern-objects.md) Keep block-scope extern objects linked in hosted CupidC
- [0059](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0059-cupidc-block-scope-typedefs.md) Keep block-scope typedef names lexical in hosted CupidC
- [0060](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0060-cupidc-block-scope-function-declarations.md) Keep block-scope function names lexical in hosted CupidC
- [0061](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0061-cupidc-block-scope-enums.md) Keep block enumerators in the lexical binding stream
- [0062](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0062-cupidc-nested-block-enum-definitions.md) Preserve the lexical activation point of block enum definitions

</details>

## Values wider than a word

A 64-bit integer needs two i386 words. Addition carries into the high word.
Signed comparison starts with the high words and uses unsigned ordering for
equal high halves. Wide switches must compare both halves. Division, shifts
across the word boundary and variadic reads need the same signedness and
storage rules.

Copying floating bytes and doing floating arithmetic are separate operations.
A plain copy must preserve the payload. A float passed through an ellipsis
becomes a double. Inspect both the stack bytes and the return channel when
testing these paths.

<details>
<summary>Original decisions 0063-0079</summary>

- [0063](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0063-cupidc-bit-field-assignments.md) Preserve stored values for represented bit-field assignments
- [0064](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0064-cupidc-bit-field-mutation.md) Lower represented bit-field mutation through one record address
- [0065](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0065-cupidc-wide-integer-returns.md) Carry eight-byte integer returns through CupidC
- [0066](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0066-cupidc-wide-integer-object-values.md) Carry eight-byte integer object values through CupidC
- [0067](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0067-cupidc-wide-integer-parameters-and-arguments.md) Pass eight-byte integer parameters through CupidC
- [0068](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0068-cupidc-wide-integer-shifts-and-conversions.md) Lower wide integer shifts, bitwise operations, and conversions through CupidC
- [0069](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0069-cupidc-wide-integer-comparisons-and-conditions.md) Lower wide integer comparisons and conditions through CupidC
- [0070](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0070-cupidc-wide-integer-addition-subtraction-and-unary.md) Lower wide integer addition, subtraction, and unary operations through CupidC
- [0071](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0071-cupidc-wide-integer-switch-dispatch.md) Dispatch wide integer switches through CupidC
- [0072](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0072-cupidc-wide-integer-multiplication.md) Multiply wide integers through CupidC
- [0073](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0073-cupidc-wide-integer-division-and-remainder.md) Divide wide integers through CupidC
- [0074](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0074-cupidc-wide-integer-mutation.md) Mutate wide integers through CupidC
- [0075](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0075-cupidc-wide-integer-variadics.md) Pass wide integers through variadic and unprototyped calls
- [0076](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0076-cupidc-floating-scalar-transport.md) Carry floating scalar values through hosted CupidC
- [0077](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0077-cupidc-float-default-argument-promotion.md) Promote float arguments to double through hosted CupidC
- [0078](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0078-private-cupidc-tagged-control-frames.md) Tag loop and switch control in the private CupidC emitter
- [0079](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0079-cupidc-same-kind-floating-arithmetic.md) Evaluate same-kind floating arithmetic in hosted CupidC

</details>

[Decision guide](Bootstrap-history)
