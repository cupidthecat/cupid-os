# From runtime values to installed assets

For application and image maintainers. The shell compiler runs programs on the desktop. The standalone tools build the kernel and pack the files those programs open.

## Shell values and generated files

Shell CupidC has its own parser and emitter. A floating comparison must handle
unordered operands. A conditional must interpret zero correctly. Mixed-width
arrays need the element stride in bytes. A working standalone compiler does
not by itself verify any of these shell operations.

The build wraps text and emits installation tables separately. The table names
the objects that the linker must find. Keep the identity derived from the
logical path stable even when the input comes from a temporary directory. Two
paths that collapse to the same exported symbol are ambiguous.

<details>
<summary>Original decisions 0188-0206</summary>

- [0188](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0188-run-the-windows-user-build-from-the-checked-seed.md) Run the Windows user build from the checked seed
- [0189](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0189-preserve-floating-values-in-private-cupidc-unary-signs.md) Preserve floating values in private CupidC unary signs
- [0190](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0190-run-root-cupid-tools-from-the-checked-seed.md) Run root Cupid tools from the checked seed
- [0191](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0191-author-the-iso-fixture-in-the-repository.md) Author the ISO fixture in the repository
- [0192](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0192-compare-floating-scalars-in-private-cupidc.md) Compare floating scalars in private CupidC
- [0193](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0193-materialize-scalar-truth-in-private-cupidc.md) Materialize scalar truth in private CupidC
- [0194](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0194-update-floating-scalars-in-private-cupidc.md) Update floating scalars in private CupidC
- [0195](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0195-transfer-the-i386-runtime-contract-to-cupidc.md) Transfer the i386 runtime contract to CupidC
- [0196](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0196-transfer-toolchain-contracts-to-cupidc.md) Transfer the Toolchain contracts to CupidC
- [0197](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0197-align-cupid-asm-output.md) Align Cupid ASM output explicitly
- [0198](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0198-layout-private-cupidc-mixed-width-calls.md) Lay out private CupidC mixed-width calls
- [0199](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0199-compare-long-double-values-with-x87.md) Compare long-double values with x87
- [0200](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0200-type-cupiddis-raw-code-and-data-ranges.md) Type CupidDis raw ranges as code or data
- [0201](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0201-generate-installation-source-with-cupidobj.md) Generate installation source with CupidObj
- [0202](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0202-materialize-hosted-floating-truth.md) Materialize hosted floating truth
- [0203](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0203-promote-toolchain-capabilities-seed.md) Promote the toolchain capabilities seed
- [0204](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0204-transfer-installation-table-generation-to-cupidobj.md) Transfer installation-table generation to CupidObj
- [0205](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0205-promote-cupidobj-request-boundaries.md) Promote CupidObj request boundaries
- [0206](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0206-promote-cupidobj-symbol-collisions.md) Promote CupidObj symbol collision checks

</details>

## Two bugs that a build could miss

An x87 subtraction used for exponent reduction computed the opposite of x
minus round(x). Both variants decode. A numerical check caught the direction
error. Browser number operations also depend on keeping binary64 precision
across expression evaluation.

Doom can return to an earlier call through dg_longjmp. In an assignment such
as `result = dg_setjmp(env)`, the compiler must preserve the pending
destination across the second return. Saving only the return value loses the
store. Test the exit back to the shell and actual save files in
[Doom](Doom-Runtime).

<details>
<summary>Original decisions 0207-0214</summary>

- [0207](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0207-represent-forward-x87-stack-subtraction.md) Represent forward x87 stack subtraction
- [0208](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0208-promote-forward-x87-subtraction.md) Promote forward x87 stack subtraction
- [0209](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0209-correct-libm-x87-range-reduction.md) Correct libm x87 range reduction
- [0210](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0210-use-native-binary64-browser-numbers.md) Use native binary64 Browser numbers
- [0211](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0211-bridge-doom-files-to-homefs.md) Bridge Doom files to homefs
- [0212](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0212-preserve-returns-twice-call-operands.md) Preserve operands across returns-twice calls
- [0213](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0213-promote-returns-twice-capable-toolchain-seed.md) Promote the returns-twice-capable Toolchain seed
- [0214](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0214-adopt-corrected-doom-nonlocal-exit.md) Adopt corrected Doom nonlocal exit

</details>

## How shell data reaches native code

The compiler has to retain whether a floating or SIMD expression names
writable storage. A record member and a pointed-to element both need an
address for an update. Tagged records, array typedefs and unsigned values also
affect field offsets, index scaling and comparison.

CupidObj uses the first linked ELF to generate kernel symbol source. The
second link includes that compiled table. The table lets diagnostic code
resolve addresses. A raw binary alone loses the symbol information needed for
this step.

<details>
<summary>Original decisions 0215-0224</summary>

- [0215](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0215-type-private-floating-lvalues.md) Type private floating lvalues
- [0216](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0216-private-simd-arrays-and-operators.md) Keep private SIMD arrays and operators typed
- [0217](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0217-round-private-decimal-literals-exactly.md) Round private decimal literals exactly
- [0218](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0218-extend-browser-numbers-and-private-strings.md) Extend Browser numbers and private strings
- [0219](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0219-support-private-tagged-struct-typedefs.md) Preserve private record identity and checked layout
- [0220](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0220-support-private-fixed-array-typedefs.md) Preserve private typedef declarator shapes
- [0221](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0221-preserve-private-unsigned-int-semantics.md) Preserve private unsigned 32-bit semantics
- [0222](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0222-generate-kernel-symbol-source-with-cupidobj.md) Generate kernel-symbol source with CupidObj
- [0223](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0223-promote-cupidobj-kernel-symbol-source.md) Promote CupidObj kernel-symbol source generation
- [0224](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0224-transfer-kernel-symbol-source-to-cupidobj.md) Transfer kernel-symbol source generation to CupidObj

</details>

## Assets with their own formats

The SMP startup code uses a read-only wrapper. Text converts CRLF to LF and
gains a terminator. Binary assets keep their bytes. Sequential JPEG has a
separate check for the SOF0 and SOF1 forms. A progressive image can open in a
host viewer and still fail this build.

A disk template supplies the boot area and initial filesystem. The ISO fixture
tests a file crossing allocation boundaries. The Doom profile records which
inputs the compiler selected. Each has a different validation rule. See [Disk
and ISO publication](Disk-publication).

<details>
<summary>Original decisions 0225-0244</summary>

- [0225](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0225-parse-cupid-builtin-types-in-the-shared-frontend.md) Parse Cupid built-in types in the shared frontend
- [0226](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0226-decode-source-backed-shrd-forms.md) Decode source-backed SHRD forms through the shared x86 model
- [0227](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0227-transfer-the-iso-spanning-fixture-to-cupidasm.md) Transfer the ISO spanning fixture to CupidASM
- [0228](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0228-promote-cupid-types-and-shrd-toolchain-seed.md) Promote Cupid types and SHRD into the checked seed
- [0229](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0229-emit-exact-decimal-long-double-literals.md) Emit exact decimal long-double literals
- [0230](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0230-carry-object-pointers-in-private-word-parameters.md) Carry object pointers in private word parameters
- [0231](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0231-validate-sequential-jpeg-input-with-cupidobj.md) Validate sequential JPEG input with CupidObj
- [0232](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0232-pin-doom-no-iwad-recovery-in-the-fixed-frontier.md) Pin Doom no-IWAD recovery in the fixed frontier
- [0233](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0233-complete-the-private-gfxgui-binding-frontier.md) Complete the private gfxgui binding frontier
- [0234](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0234-promote-long-double-and-jpeg-toolchain-seed.md) Promote long-double and JPEG support into the checked seed
- [0235](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0235-transfer-jpeg-acceptance-to-cupidobj.md) Transfer JPEG acceptance to CupidObj
- [0236](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0236-build-the-pristine-disk-template-with-cupidobj.md) Build the pristine disk template with CupidObj
- [0237](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0237-promote-disk-template-toolchain-seed.md) Promote disk-template into the checked Toolchain seed
- [0238](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0238-publish-normal-disk-images-from-cupidobj-templates.md) Publish normal disk images from CupidObj templates
- [0239](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0239-author-deterministic-iso-fixtures-with-cupidobj.md) Author deterministic ISO fixtures with CupidObj
- [0240](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0240-promote-iso-fixture-toolchain-seed.md) Promote iso-fixture into the checked Toolchain seed
- [0241](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0241-publish-normal-iso-fixtures-with-cupidobj.md) Publish normal ISO fixtures from checked CupidObj
- [0242](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0242-author-deterministic-profile-manifests-with-cupidobj.md) Author deterministic profile manifests with CupidObj
- [0243](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0243-promote-profile-manifest-toolchain-seed.md) Promote profile-manifest into the checked Toolchain seed
- [0244](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0244-publish-the-doom-profile-manifest-with-checked-cupidobj.md) Publish the Doom profile manifest with checked CupidObj

</details>

## Windows images and x87 data

Windows tools use a fixed PE32 layout and declared imports. The linker
supplies import address slots that code calls indirectly. Linux tools use ELF.
Both can start from i386 relocatable objects.

A long double has an x87 payload and storage padding. Numeric conversions,
constant folding and serialization must agree. A static initializer and a
runtime calculation exercise different code paths. Comparisons that involve
NaNs also exercise the parity condition in the shared instruction table.

<details>
<summary>Original decisions 0245-0260</summary>

- [0245](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0245-let-artifact-publishers-create-output-directories.md) Let artifact publishers create output directories
- [0246](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0246-use-one-checked-seed-runner-for-production-tool-calls.md) Use one checked-seed runner for production tool calls
- [0247](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0247-serialize-fixed-layout-pe32-images-with-cupidld.md) Serialize fixed-layout PE32 images with CupidLD
- [0248](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0248-link-deterministic-pe32-imports-and-run-a-cupid-built-windows-command.md) Link deterministic PE32 imports and run a Cupid-built Windows command
- [0249](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0249-complete-private-unsigned-word-conversions-and-remainder-assignment.md) Complete private unsigned-word conversion and remainder assignment
- [0250](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0250-convert-hosted-floating-values-to-unsigned-words.md) Convert hosted floating values to unsigned words
- [0251](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0251-emit-exact-static-long-double-data.md) Emit exact static long-double data
- [0252](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0252-share-x87-integer-memory-forms.md) Share x87 integer memory forms
- [0253](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0253-convert-runtime-integers-and-long-double.md) Convert between runtime integers and long double
- [0254](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0254-convert-static-integers-and-long-double.md) Convert static integers and long double
- [0255](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0255-fold-static-long-double-controls.md) Fold static long-double controls
- [0256](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0256-accept-canonical-static-x87-payloads.md) Accept canonical static x87 payloads
- [0257](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0257-descend-private-multidimensional-simd-arrays.md) Descend private multidimensional SIMD arrays
- [0258](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0258-promote-pe-and-x87-toolchain-seed.md) Promote PE and x87 capabilities into the checked Toolchain seed
- [0259](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0259-share-parity-setcc-predicates.md) Share parity SETcc predicates
- [0260](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0260-fold-static-long-double-arithmetic.md) Fold static long-double arithmetic with target semantics

</details>

## Checking production output

Size limits catch unexpected growth in published artifacts. Decode checks
answer a different question about the machine code. Both matter for a
bootloader or a trampoline with a fixed reservation. The syscall check
separately compares the ABI visible to user programs.

The Windows port exercised CupidDis and CupidLD before running the whole seed.
A large function frame has to touch intervening stack pages as the stack
grows. A function can therefore compile and link successfully yet fault at
entry on just one host.

<details>
<summary>Original decisions 0261-0275</summary>

- [0261](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0261-serialize-shared-graphics-ownership.md) Serialize shared graphics ownership across processes
- [0262](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0262-enforce-typed-cupiddis-code-validation.md) Enforce typed CupidDis code validation
- [0263](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0263-update-hosted-floating-scalars.md) Update hosted floating scalars
- [0264](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0264-run-the-user-abi-check-with-cupidc.md) Run the user ABI check with CupidC
- [0265](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0265-promote-parity-floating-and-strict-inspection-seed.md) Promote parity, floating, and strict inspection support
- [0266](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0266-index-x86-decode-candidates.md) Index x86 decode candidates
- [0267](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0267-lock-cupid-owned-artifact-sizes.md) Lock Cupid-owned artifact sizes
- [0268](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0268-run-cupid-built-cupiddis-on-windows.md) Run four Cupid-built tools on Windows
- [0269](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0269-run-cupid-built-cupidld-on-windows.md) Run Cupid-built CupidLD on Windows
- [0270](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0270-expose-cupid-language-mode-in-the-hosted-driver.md) Expose Cupid language mode in the hosted driver
- [0271](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0271-validate-the-smp-trampoline-with-cupiddis.md) Validate the SMP trampoline with CupidDis
- [0272](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0272-adopt-a-checked-native-windows-execution-seed.md) Adopt a checked native Windows execution seed
- [0273](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0273-update-private-derived-floating-lvalues.md) Update private derived floating lvalues
- [0274](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0274-commit-the-native-windows-tool-stack.md) Commit the native Windows tool stack
- [0275](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0275-probe-large-hosted-cupidc-frames.md) Probe large hosted CupidC frames

</details>

[Decision guide](Bootstrap-history)
