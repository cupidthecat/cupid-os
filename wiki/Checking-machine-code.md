# What CupidDis checks

For assembly authors and reviewers. Start with [CupidDis](CupidDis) for commands. The checks below explain why a readable listing can still fail the build.

## Find the right instruction boundaries

CupidASM can emit a relocatable object or a raw image. An object carries
section and symbol information. For raw boot code the assembler also writes a
range map. It tells the reader which bytes are data, which are code and where
16-bit decoding changes to 32-bit decoding.

Always save the map from the same assembly as the image. Starting a 32-bit
decode in a 16-bit range can change the length of an immediate and shift every
instruction that follows. The bootloader and SMP startup image each have a
checked layout.

<details>
<summary>Original decisions 0276-0284</summary>

- [0276](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0276-link-kernel-cupidasm-aot-with-cupidld.md) Link kernel CupidASM AOT with CupidLD
- [0277](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0277-publish-source-derived-raw-layout-maps.md) Publish source-derived raw layout maps
- [0278](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0278-add-a-native-windows-fixed-point-driver.md) Add a native Windows fixed-point driver
- [0279](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0279-prove-post-change-fixed-points-through-convergence.md) Prove post-change fixed points through convergence
- [0280](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0280-promote-the-clean-stage-four-linux-seed.md) Promote the clean stage-four Linux seed
- [0281](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0281-promote-the-clean-stage-four-windows-seed.md) Promote the clean stage-four Windows seed
- [0282](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0282-budget-and-isolate-the-heavyweight-cupidc-object-contract.md) Budget and isolate the heavyweight CupidC object contract
- [0283](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0283-run-the-normal-boot-edge-through-the-guarded-raw-image-transaction.md) Run the normal boot edge through the guarded raw-image transaction
- [0284](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0284-enforce-cupidc-source-suffix-ownership-in-the-build-audit.md) Enforce CupidC source suffix ownership in the build audit

</details>

## Match relocations to operands

A call might decode as five bytes, an opcode followed by a four-byte
displacement. Moving its relocation one byte earlier can leave the original
instruction perfectly readable. The linker would overwrite the opcode.

The ELF reader rejects overlapping relocation sites. In executable sections
CupidDis then checks that each R_386_PC32 starts on a four-byte relative field
and each R_386_32 on a four-byte non-relative field. A field has one owner. A
data relocation does not need to name an instruction operand.

<details>
<summary>Original decisions 0285-0297</summary>

- [0285](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0285-reject-ambiguous-raw-cupidasm-source-controls.md) Reject ambiguous raw CupidASM source controls
- [0286](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0286-guard-cupidasm-object-publication-with-cupiddis.md) Guard CupidASM object publication with CupidDis
- [0287](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0287-convert-runtime-integer-and-floating-conditional-arms.md) Convert runtime integer and floating conditional arms
- [0288](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0288-apply-runtime-integer-and-long-double-usual-conversions.md) Apply runtime integer and long-double usual conversions
- [0289](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0289-convert-wide-integers-to-float-and-double.md) Convert wide integers to float and double
- [0290](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0290-validate-executable-relocation-ownership.md) Validate executable relocation ownership
- [0291](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0291-require-independent-cupidc-source-suffix-provenance.md) Require independent CupidC source suffix provenance
- [0292](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0292-promote-strict-relocation-production-seeds.md) Promote strict relocation production seeds
- [0293](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0293-round-hosted-decimal-literals-exactly.md) Round hosted decimal literals exactly
- [0294](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0294-update-private-whole-simd-lvalues.md) Update private whole SIMD lvalues
- [0295](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0295-run-the-user-syscall-abi-contract-natively-on-windows.md) Run the user syscall ABI contract natively on Windows
- [0296](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0296-support-mixed-floating-compound-assignments.md) Support mixed floating compound assignments
- [0297](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0297-run-artifact-size-policy-through-a-cupidc-contract.md) Run artifact-size policy through a CupidC contract

</details>

## Check where a branch lands

The instruction catalog has encoding and decoding tests. A fast lookup can
discard irrelevant candidates, but must retain their original precedence among
matches. Local relative branches need a second check after decoding. The
target must start an instruction in the right mode. A target in the middle of
an instruction or in a data table fails.

For an object, distinguish a local displacement from a field the linker will
resolve. Inspect the final executable again after placement. An indirect call
through a function pointer also depends on the signature retained by the
compiler. Decoding cannot establish that signature.

<details>
<summary>Original decisions 0298-0313</summary>

- [0298](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0298-prove-every-shared-x86-catalogue-form.md) Prove every shared x86 catalogue form
- [0299](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0299-pass-private-simd-values-through-cdecl.md) Pass private SIMD values through cdecl
- [0300](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0300-validate-local-relative-targets-in-raw-images.md) Validate local relative targets in raw images
- [0301](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0301-retain-local-function-pointer-signatures-in-private-cupidc.md) Retain local function-pointer signatures in private CupidC
- [0302](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0302-run-toolchain-manifest-verification-through-a-cupidc-contract.md) Run Toolchain manifest verification through a CupidC contract
- [0303](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0303-retain-typedef-callback-signatures-in-private-cupidc.md) Retain typedef callback signatures in private CupidC
- [0304](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0304-author-toolchain-publication-manifests-with-cupidc.md) Author Toolchain publication manifests with CupidC
- [0305](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0305-promote-and-adopt-local-relative-target-checks.md) Promote and adopt local relative target checks
- [0306](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0306-retain-global-typedef-callback-signatures-in-private-cupidc.md) Retain global typedef callback signatures in private CupidC
- [0307](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0307-author-toolchain-fixed-point-evidence-from-stage-pairs.md) Author Toolchain fixed-point evidence from stage pairs
- [0308](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0308-bind-the-smp-trampoline-to-cupidasm-raw-layout-metadata.md) Bind the SMP trampoline to CupidASM raw layout metadata
- [0309](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0309-validate-local-relative-targets-in-relocatable-objects.md) Validate local relative targets in relocatable objects
- [0310](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0310-retain-automatic-callback-typedef-signatures-in-private-cupidc.md) Retain automatic callback typedef signatures in private CupidC
- [0311](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0311-pin-checked-contract-imports-to-the-checkout.md) Pin checked contract imports to the checkout
- [0312](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0312-promote-and-adopt-relocatable-local-target-checks.md) Promote and adopt relocatable local-target checks
- [0313](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0313-initialize-private-cupidc-global-callbacks-from-functions.md) Initialize private CupidC global callbacks from functions

</details>

## Check function entries

An entry point can be inside an executable section yet miss the beginning of
an instruction. Code anchors tie the entry and typed functions to decoded
starts. For assembly, declare a function with `global name:function`. Ordinary
exported data is not a function.

Check the relocatable input, the linked ELF and any PE32 output at their
respective boundaries. For a Windows tool, also check the expected entry and
imports. A plausible call through the wrong import slot will still decode.

<details>
<summary>Original decisions 0314-0337</summary>

- [0314](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0314-validate-local-targets-in-linked-elf32-images.md) Validate local targets in linked ELF32 images
- [0315](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0315-retain-raw-callback-signatures-in-private-cupidc.md) Retain raw callback signatures in private CupidC
- [0316](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0316-validate-the-windows-seed-in-cupsize2.md) Validate the Windows seed in CUPSIZE2
- [0317](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0317-compare-bootstrap-stages-with-retained-seed-bytes.md) Compare bootstrap stages with retained seed bytes
- [0318](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0318-promote-and-adopt-linked-local-target-checks.md) Promote and adopt linked local-target checks
- [0319](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0319-retain-explicit-function-addresses-in-private-callbacks.md) Retain explicit function addresses in private callbacks
- [0320](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0320-validate-static-elf32-code-anchors.md) Validate static ELF32 code anchors
- [0321](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0321-retain-typedef-callback-signatures-on-private-record-fields.md) Retain typedef callback signatures on private record fields
- [0322](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0322-run-the-toolchain-manifest-author-natively-on-windows.md) Run the Toolchain manifest author natively on Windows
- [0323](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0323-promote-and-adopt-static-elf-code-anchor-checks.md) Promote and adopt static ELF code-anchor checks
- [0324](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0324-accept-grouped-runtime-function-addresses.md) Accept grouped runtime function addresses
- [0325](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0325-call-retained-private-callback-fields-directly.md) Call retained private callback fields directly
- [0326](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0326-inspect-user-elfs-before-publication.md) Inspect user ELFs before publication
- [0327](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0327-audit-all-active-assembly-ownership.md) Audit all active assembly ownership
- [0328](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0328-retain-private-callback-field-array-signatures.md) Retain private callback field array signatures
- [0329](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0329-retry-transient-native-tool-cleanup-locks.md) Retry transient native-tool cleanup locks
- [0330](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0330-support-data-backed-raw-callback-arrays.md) Support data-backed raw callback arrays
- [0331](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0331-retain-nested-callback-parameter-signatures.md) Retain nested callback-parameter signatures
- [0332](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0332-publish-fixed-signatures-for-private-kernel-bindings.md) Publish fixed signatures for private kernel bindings
- [0333](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0333-publish-nested-callback-kernel-binding-signatures.md) Publish nested callback kernel binding signatures
- [0334](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0334-expose-typed-raw-cupiddis-kernel-requests.md) Expose typed raw CupidDis kernel requests
- [0335](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0335-type-assembly-functions-and-certify-relocatable-code-anchors.md) Type assembly functions and certify relocatable code anchors
- [0336](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0336-promote-and-adopt-assembly-function-anchors.md) Promote and adopt assembly function anchors
- [0337](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0337-expose-raw-and-relocatable-cupidasm-kernel-artifacts.md) Expose raw and relocatable CupidASM kernel artifacts

</details>

## Keep the image and its evidence together

The v2 raw map carries source-resolved control transfers as well as ranges.
Local, external and unprovable edges have different meanings. The validator
compares the source evidence with the decoded mode, address and target. For a
far transfer the segment matters too.

The hosted assembler stages image and map together. A pending record describes
an unfinished replacement. A matching commit record lets recovery finish
cleanup. Keep both files, markers and backups together after an interrupted
publication. Copying a map from a previous build can hide the very discrepancy
you need to investigate.

<details>
<summary>Original decisions 0338-0351</summary>

- [0338](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0338-inspect-cupid-built-pe32-tools-with-cupiddis.md) Inspect Cupid-built PE32 tools with CupidDis
- [0339](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0339-start-cupidbuild-with-guarded-object-publication.md) Start CupidBuild with guarded object publication
- [0340](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0340-bind-raw-control-transfers-to-source-resolved-targets.md) Bind raw control transfers to source-resolved targets
- [0341](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0341-bridge-windows-source-growth-with-checked-linux-cupidc.md) Bridge Windows source growth with checked Linux CupidC
- [0342](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0342-validate-seed-contracts-inside-cupidbuild.md) Validate seed contracts inside CupidBuild
- [0343](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0343-close-the-source-head-cupidbuild-link.md) Close the source-head CupidBuild link
- [0344](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0344-validate-the-complete-checked-seed-in-cupidbuild.md) Validate the complete checked seed in CupidBuild
- [0345](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0345-separate-checked-seeds-from-six-tool-candidates.md) Separate checked seeds from six-tool candidates
- [0346](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0346-certify-six-tool-candidate-images-with-cupiddis.md) Certify six-tool candidate images with CupidDis
- [0347](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0347-certify-fixed-point-objects-and-cupidbuild-startup-anchors.md) Certify fixed-point objects and CupidBuild startup anchors
- [0348](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0348-complete-raw-map-v2-and-transactional-hosted-publication.md) Complete raw-map v2 and transactional hosted publication
- [0349](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0349-parse-exact-hexadecimal-floating-constants.md) Parse exact hexadecimal floating constants
- [0350](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0350-reuse-cupiddis-strict-decode-maps.md) Reuse CupidDis strict decode maps
- [0351](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0351-allocate-automatic-raw-callback-arrays.md) Allocate automatic raw callback arrays

</details>

[Decision guide](Bootstrap-history)
