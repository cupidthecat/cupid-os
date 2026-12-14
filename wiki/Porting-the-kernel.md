# How the compiler took over the kernel

For kernel and toolchain developers. These decisions explain why the build has several compiler profiles and why a passing compile alone could never establish a working port.

## First build the compiler

A raw boot image needs a map because it mixes data with code of different
widths. The hosted tools needed a different foundation, a runtime that could
start an i386 process, open files and report failure without the host C
library. The first compiler rebuild tested its own sources. Later builds
compared the rest of the tools as well.

The production rule is to keep the active code intact, including the vendor
sources. A compiler limitation gets a small reproducer. Once the tool accepts
it, check a real object and exercise the result. The read-only TempleOS tree
contributes no objects or progress counts.

<details>
<summary>Original decisions 0080-0092</summary>

- [0080](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0080-cupiddis-raw-mode-maps.md) Decode mixed-mode raw images with caller-supplied ranges
- [0081](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0081-cupidc-self-host-source-frontier.md) Compile the hermetic Toolchain source frontier with hosted CupidC
- [0082](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0082-cupidc-i386-linux-host-abi.md) Compile the hosted adapters against a checked i386 Linux ABI
- [0083](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0083-shared-x86-conditional-moves.md) Add i686 conditional moves to the shared x86 model
- [0084](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0084-cupidobj-canonical-text-wrapping.md) Canonicalize embedded text in CupidObj
- [0085](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0085-static-i386-host-adapter-link-tracer.md) Link one CupidC host adapter with CupidASM and CupidLD
- [0086](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0086-cupid-built-i386-linux-tools.md) Run Cupid-built tools on a repository-owned i386 Linux runtime
- [0087](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0087-cupidc-immediate-pointer-qualification.md) Preserve safe immediate pointer qualification conversions
- [0088](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0088-cupid-built-cupidc-driver.md) Run CupidC as a Cupid-built i386 Linux compiler
- [0089](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0089-cupidc-i386-compiler-fixed-point.md) Establish a static i386 CupidC compiler fixed point
- [0090](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0090-static-i386-toolchain-fixed-point.md) Establish a static i386 Cupid Toolchain fixed point
- [0091](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0091-cupidc-floating-width-conversions.md) Convert floating widths in hosted CupidC
- [0092](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0092-checked-i386-linux-bootstrap-seed.md) Check in the static i386 Linux bootstrap seed

</details>

## Crypto, drivers and atomics

Certificate code needed typed null pointers and declarations for arrays with
an unspecified bound. The random source needed machine instructions. SMP and
driver code added atomic operations, register constraints and width-sensitive
port I/O. A one-byte port access and a four-byte access have different effects
even when the address matches.

GNU inline assembly support follows the operand shapes used by these sources.
Check the constraints, clobbers and generated instruction together. Acceptance
of one template does not imply support for arbitrary GNU assembly.

<details>
<summary>Original decisions 0093-0108</summary>

- [0093](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0093-cupidc-kernel-crypto-cohort.md) Compile the first kernel crypto cohort with CupidC
- [0094](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0094-cupidc-typed-null-and-external-array-addresses.md) Lower typed nulls and external unspecified-bound arrays in CupidC
- [0095](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0095-boot-exercise-the-cupidc-crypto-cohort.md) Boot-exercise the complete CupidC crypto cohort
- [0096](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0096-cupidc-active-gnu-inline-assembly.md) Support the active CSPRNG inline assembly in CupidC
- [0097](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0097-refresh-the-checked-i386-linux-seed.md) Refresh the checked i386 Linux seed from stage three
- [0098](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0098-cupidc-complete-kernel-crypto-cohort.md) Give CupidC the complete kernel crypto cohort
- [0099](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0099-cupidc-operand-free-gnu-assembly.md) Represent operand-free GNU assembly statements in CupidC
- [0100](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0100-cupidc-pointer-output-gnu-assembly.md) Emit the per-CPU pointer-output GNU assembly load
- [0101](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0101-cupidc-gnu-atomic-builtins.md) Add the SMP integer atomic builtins to CupidC
- [0102](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0102-refresh-seed-for-smp-compiler-support.md) Refresh the checked seed with the SMP compiler additions
- [0103](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0103-build-smp-discovery-with-checked-seed-cupidc.md) Build SMP discovery with checked-seed CupidC
- [0104](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0104-build-e1000-desktop-socket-and-tcp-with-cupidc.md) Build e1000, desktop, socket, and TCP with checked-seed CupidC
- [0105](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0105-cupidc-width-aware-port-io-gnu-assembly.md) Support width-aware port I/O GNU assembly in CupidC
- [0106](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0106-refresh-seed-for-port-io-compiler-support.md) Refresh the checked seed with port-I/O compiler support
- [0107](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0107-cupidc-gnu-atomic-fetch-or.md) Add GNU atomic fetch-or to CupidC
- [0108](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0108-refresh-seed-for-atomic-fetch-or.md) Refresh the checked seed for atomic fetch-or

</details>

## Which inputs count

Ownership follows the active build graph. A generated installation table, a
user executable and a vendor translation unit each need a real producer. The
source map keeps logical build names stable when files move. A .cc suffix here
identifies CupidC input. It does not select C++.

An apparently unused entity may be referenced from assembly. The compiler has
to retain it. A memory output describes bytes the instruction writes, and an
input pointer describes the address it reads. These distinctions matter for
register saves, flags and port operations. USB adds another lifetime problem
covered in [Runtime behavior](Runtime-behavior).

<details>
<summary>Original decisions 0109-0126</summary>

- [0109](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0109-usb-reconciliation-and-lifetime-ownership.md) USB reconciliation and lifetime ownership
- [0110](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0110-cupidc-production-cutover.md) CupidC production cutover for port I/O and USB controllers
- [0111](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0111-expand-cupidc-production-ownership.md) Expand checked CupidC ownership to 116 normal-build sources
- [0112](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0112-check-generated-and-user-cupidc-builds.md) Build generated tables and example programs with checked Cupid tools
- [0113](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0113-expand-the-source-driven-cupidc-frontier.md) Expand the source-driven CupidC frontier
- [0114](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0114-refresh-seed-for-the-source-driven-frontier.md) Refresh the checked seed for the source-driven frontier
- [0115](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0115-transfer-the-source-driven-roots-to-cupidc.md) Transfer the source-driven roots to CupidC
- [0116](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0116-retain-gnu-used-entities-in-cupidc.md) Retain GNU used entities in CupidC
- [0117](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0117-emit-privileged-register-assembly-in-cupidc.md) Emit privileged register assembly in CupidC
- [0118](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0118-cupidc-call-next-gnu-assembly.md) Capture the next instruction address with CupidC
- [0119](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0119-cupidc-fxsave-pointer-input-assembly.md) Emit pointer-input FXSAVE assembly in CupidC
- [0120](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0120-use-dx-for-gnu-nd-port-operands.md) Use DX for GNU Nd port operands
- [0121](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0121-cupidc-machine-state-memory-outputs.md) Emit machine-state snapshots through GNU memory outputs
- [0122](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0122-refresh-seed-for-gnu-assembly-frontier.md) Refresh the checked seed for the GNU assembly frontier
- [0123](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0123-transfer-gnu-assembly-frontier-to-cupidc.md) Transfer the GNU assembly frontier to CupidC
- [0124](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0124-name-production-cupidc-sources-consistently.md) Name production CupidC sources consistently
- [0125](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0125-represent-decimal-floating-scalars.md) Represent decimal floating scalars
- [0126](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0126-name-fixed-point-sources-consistently.md) Name fixed-point sources consistently

</details>

## Why the user ABI has its own check

The kernel once wrote a 136-byte directory entry with a 128-byte name while
the user header reserved 72 bytes. A short filename could make a directory
listing look fine. The build now checks the shared layout. Compare structure
sizes, member offsets and the function table when changing either side.

The fixed-point build also freezes source bytes. Comparing hashes before and
after a stage alone would miss an edit that was reversed while the compiler
ran. Forced includes and their order are part of that input.

<details>
<summary>Original decisions 0127-0142</summary>

- [0127](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0127-lock-the-external-program-syscall-abi.md) Lock the external program syscall ABI
- [0128](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0128-bound-private-cupidc-statement-depth.md) Bound private CupidC statement depth
- [0129](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0129-refresh-seed-and-transfer-cupidc-lexer.md) Refresh the seed and transfer the CupidC lexer
- [0130](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0130-run-user-cupid-tools-natively-on-windows.md) Run user Cupid tools natively on Windows
- [0131](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0131-finalize-c11-external-inline-definitions.md) Finalize C11 external inline definitions
- [0132](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0132-shared-x86-immediate-multiply.md) Share immediate three-operand multiply encodings
- [0133](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0133-freeze-user-abi-inputs-and-isolate-runtime-boots.md) Freeze user ABI inputs and isolate runtime boots
- [0134](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0134-refresh-seed-for-shared-x86-and-external-inline.md) Refresh the seed for shared x86 and external inline support
- [0135](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0135-transfer-nuked-opl3-to-cupidc.md) Transfer Nuked OPL3 to checked CupidC
- [0136](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0136-represent-static-floating-constant-data.md) Represent static floating constant data
- [0137](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0137-emit-c-floating-comparisons.md) Emit C floating comparisons
- [0138](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0138-refresh-seed-for-floating-data-and-comparisons.md) Refresh the seed for floating data and comparisons
- [0139](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0139-transfer-jpeg-and-glyph-rasterization-to-cupidc.md) Transfer JPEG and glyph rasterization to CupidC
- [0140](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0140-expose-ordered-forced-includes.md) Expose ordered forced includes in the CupidC driver
- [0141](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0141-retain-cupidc-function-codegen-attributes.md) Retain CupidC function code generation attributes
- [0142](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0142-freeze-fixed-point-source-closure.md) Freeze the fixed-point source closure

</details>

## Floating point and assembly boundaries

Padding NOPs still have to decode. An empty assembly statement can be a memory
barrier. A file-scope function can supply a symbol without a C body. Naked
interrupt wrappers must keep their own entry and return sequence.

The math library exposed x87 stack order, mixed operand widths, SSE2 register
constraints and conversions to wide unsigned integers. Test the result as well
as the opcode. In particular, reversing a subtraction in exponent range
reduction changes the answer while both instructions remain legal.

<details>
<summary>Original decisions 0143-0173</summary>

- [0143](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0143-share-ordinary-padding-nops.md) Share ordinary compiler padding NOPs
- [0144](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0144-recognize-exact-clang-prefix-padding.md) Recognize exact Clang repeated-prefix padding
- [0145](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0145-retain-empty-memory-assembly-barriers.md) Retain empty memory assembly barriers
- [0146](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0146-represent-ldmxcsr-memory-inputs.md) Represent LDMXCSR memory inputs
- [0147](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0147-evaluate-static-floating-arithmetic.md) Evaluate static floating arithmetic with target semantics
- [0148](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0148-represent-movss-float-memory-assembly.md) Represent MOVSS float memory assembly
- [0149](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0149-gate-doom-implicit-function-declarations.md) Gate Doom implicit function declarations
- [0150](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0150-represent-x87-sine-memory-assembly.md) Represent x87 sine memory assembly
- [0151](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0151-gate-doom-function-data-pointer-conversions.md) Gate Doom function and data pointer conversions
- [0152](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0152-retain-narrow-bit-field-promotion-provenance.md) Retain narrow bit-field promotion provenance
- [0153](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0153-represent-union-initializer-lists.md) Represent one active union initializer
- [0154](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0154-represent-x87-round-down-memory-assembly.md) Represent x87 round-down memory assembly
- [0155](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0155-represent-task23-file-scope-assembly.md) Represent the Task 23 file-scope assembly wrappers
- [0156](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0156-represent-naked-ipi-wrappers.md) Represent naked IPI wrappers
- [0157](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0157-represent-descriptor-table-segment-assembly.md) Represent descriptor-table and segment assembly
- [0158](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0158-promote-current-toolchain-seed.md) Promote the current toolchain seed
- [0159](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0159-normalize-gnu-named-assembly-operands.md) Normalize GNU named assembly operands
- [0160](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0160-represent-flags-restore-assembly.md) Represent flags-restore assembly
- [0161](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0161-represent-x87-double-pow-memory-assembly.md) Represent x87 double-power memory assembly
- [0162](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0162-represent-x87-mixed-width-powf-memory-assembly.md) Represent x87 mixed-width powf memory assembly
- [0163](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0163-represent-sqrtsd-register-assembly.md) Represent the sqrtsd register statement
- [0164](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0164-represent-x87-atan2-memory-assembly.md) Represent the x87 atan2 memory statement
- [0165](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0165-represent-x87-exp-memory-assembly.md) Represent the x87 exp memory statement
- [0166](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0166-represent-fabs-file-scope-assembly.md) Represent the fabs file-scope assembly
- [0167](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0167-transfer-fpu-percpu-smp-to-cupidc.md) Transfer FPU, per-CPU, and SMP roots to CupidC
- [0168](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0168-represent-fixed-register-input-overlap.md) Represent fixed-register input overlap
- [0169](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0169-represent-libm-rounding-file-scope-assembly.md) Represent the libm rounding wrappers
- [0170](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0170-represent-double-to-unsigned-wide-conversion.md) Represent double to unsigned wide conversion
- [0171](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0171-represent-libm-fmod-file-scope-assembly.md) Represent the libm remainder wrappers
- [0172](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0172-represent-libm-exp-log-file-scope-assembly.md) Represent the libm exponent and logarithm wrappers
- [0173](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0173-represent-libm-cdecl-bridges.md) Represent the libm cdecl bridges

</details>

## Booting the larger kernel

The entry code clears BSS before ordinary C can rely on zero initialization.
SIMD, string code and the Doom compatibility layer then joined the CupidC
build. The full image exceeded the earlier reservation. The bootloader,
linker, physical allocator and external application base had to agree on a
larger map.

An old executable can still contain a valid ELF header and load at the wrong
address. Relink ordinary external programs at 0x01C00000. See the [memory
map](ELF-Programs#memory-model) and [Doom runtime](Doom-Runtime).

<details>
<summary>Original decisions 0174-0187</summary>

- [0174](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0174-promote-libm-capable-toolchain-seed.md) Promote the libm-capable Toolchain seed
- [0175](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0175-represent-kernel-entry-bss-clear-assembly.md) Represent kernel-entry BSS-clear assembly
- [0176](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0176-transfer-libm-to-cupidc.md) Transfer libm to CupidC
- [0178](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0178-represent-active-packed-sse2-assembly.md) Represent the active packed SSE2 assembly
- [0179](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0179-promote-bss-and-simd-capable-toolchain-seed.md) Promote the BSS and SIMD capable Toolchain seed
- [0180](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0180-transfer-kernel-entry-and-simd-to-cupidc.md) Transfer kernel entry and SIMD to CupidC
- [0181](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0181-transfer-string-to-cupidc.md) Transfer the core string root to CupidC
- [0182](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0182-complete-doom-compatibility-object-frontier.md) Complete the Doom compatibility object frontier
- [0183](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0183-promote-doom-capable-toolchain-seed.md) Promote the Doom-capable Toolchain seed
- [0184](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0184-transfer-doom-to-cupidc.md) Transfer Doom to CupidC
- [0185](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0185-accept-page-aligned-kernel-stack-tops.md) Accept page-aligned kernel stack tops
- [0186](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0186-promote-stack-top-capable-toolchain-seed.md) Promote the stack-top-capable Toolchain seed
- [0187](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0187-expand-kernel-and-relocate-external-elf.md) Expand the kernel map and relocate external ELF programs

</details>

[Decision guide](Bootstrap-history)
