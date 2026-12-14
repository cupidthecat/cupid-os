# How seeds become a release

For SDK and release maintainers. Use [Host builds](Host-Builds) for commands. These checks distinguish a local rebuild, a reproducible generation and a reviewed release.

## Start with a known producer

A five-tool manifest could not describe a release containing its own new
coordinator. The six-tool format records the parent and build plan. CupidC,
CupidASM and CupidLD produce the tool executables. CupidBuild schedules their
work, CupidDis inspects it and CupidObj handles packaging.

The release record binds the host sets. Follow bootstrap/seeds/release.json to
the corresponding manifest and compare names, sizes and hashes. A fresh build
can reproduce its own output without matching the installed release. Updating
the checked seeds requires a separate review.

<details>
<summary>Original decisions 0352-0357</summary>

- [0352](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0352-non-self-referential-six-tool-seed-manifests.md) Define non-self-referential six-tool seed manifests
- [0353](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0353-promote-paired-six-tool-seeds.md) Promote the paired six-tool seeds
- [0354](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0354-transfer-cupidasm-object-publication-to-cupidbuild.md) Transfer CupidASM object publication to CupidBuild
- [0355](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0355-add-typed-raw-assembly-to-cupidbuild.md) Add typed raw assembly to CupidBuild
- [0356](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0356-refresh-paired-seeds-for-guarded-raw-assembly.md) Refresh the paired seeds for guarded raw assembly
- [0357](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0357-transfer-cupidasm-raw-publication-to-cupidbuild.md) Transfer guarded raw publication to CupidBuild

</details>

## Who can run a job

The general runner accepts a limited set of tools and argument forms.
Assembly, JPEG and kernel symbol generation use dedicated commands. Each
command knows which inputs to capture and what a successful result looks like.
A process exit code alone cannot establish that a JPEG object contains the
right bytes.

A job needs the correct platform driver and a usable output parent. Check the
selected seed before debugging a tool that refuses a valid option. The source
tree can have a command that an earlier binary lacks.

<details>
<summary>Original decisions 0358-0368</summary>

- [0358](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0358-add-a-native-checked-cupidobj-runner.md) Add a native checked CupidObj runner
- [0359](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0359-remove-the-windows-fixed-point-cupidc-bridge.md) Remove the Windows fixed-point CupidC bridge
- [0360](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0360-extend-and-prove-the-native-checked-tool-runner.md) Extend and prove the native checked-tool runner
- [0361](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0361-promote-the-checked-tool-runner.md) Promote the checked-tool runner
- [0362](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0362-run-direct-cupidobj-recipes-with-cupidbuild.md) Run direct CupidObj recipes with CupidBuild
- [0363](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0363-run-kernel-links-with-cupidbuild.md) Run kernel links with CupidBuild
- [0364](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0364-add-typed-jpeg-publication-to-cupidbuild.md) Add typed JPEG publication to CupidBuild
- [0365](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0365-provide-hosted-stddef-for-bootstrap.md) Provide hosted stddef for bootstrap
- [0366](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0366-admit-the-59-input-seed-transition.md) Admit the 59-input seed transition
- [0367](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0367-promote-stddef-and-typed-jpeg-seeds.md) Promote the stddef and typed JPEG seeds
- [0368](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0368-run-jpeg-publication-with-cupidbuild.md) Run JPEG publication with CupidBuild

</details>

## Why a kernel build links twice

The first ELF supplies addresses for the generated kernel symbols. CupidObj
emits source, CupidC compiles it and CupidLD links again in the prescribed
order. Flatten the final ELF. Keep the ELF for inspection and the raw kernel
for the boot image.

A Doom profile records the compiler's selection of sources and headers. A
different profile or changed input invalidates the result even if the output
filename is unchanged. Compare the job request and profile before comparing
bytes.

<details>
<summary>Original decisions 0369-0383</summary>

- [0369](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0369-add-typed-kernel-symbol-publication-to-cupidbuild.md) Add typed kernel-symbol publication to CupidBuild
- [0370](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0370-promote-kernel-symbol-cupidbuild-seeds.md) Promote the kernel-symbol CupidBuild seeds
- [0371](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0371-transfer-kernel-symbol-publication-to-cupidbuild.md) Transfer kernel-symbol publication to CupidBuild
- [0372](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0372-add-typed-kernel-flattening-to-cupidbuild.md) Add typed kernel flattening to CupidBuild
- [0373](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0373-accept-adjacent-v2-seed-parents.md) Accept adjacent v2 seed parent pairs
- [0374](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0374-promote-kernel-flattening-cupidbuild-seeds.md) Promote the kernel-flattening CupidBuild seeds
- [0375](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0375-transfer-kernel-flatten-to-cupidbuild.md) Transfer normal kernel flattening to CupidBuild
- [0376](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0376-admit-cupidc-to-the-checked-tool-runner.md) Admit CupidC to the checked-tool runner
- [0377](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0377-add-typed-doom-profile-publication-to-cupidbuild.md) Add typed Doom profile publication to CupidBuild
- [0379](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0379-bring-kernel-cupidasm-publication-to-linked-recovery.md) Bring kernel CupidASM publication to linked recovery
- [0380](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0380-advance-the-promoted-v2-parent-window.md) Advance the promoted v2 parent window
- [0381](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0381-give-guarded-callers-output-publication-ownership.md) Let guarded callers own output publication
- [0382](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0382-promote-profile-publication-seeds.md) Promote the profile-publication seeds
- [0383](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0383-transfer-doom-profile-publication-to-cupidbuild.md) Transfer Doom profile publication to CupidBuild

</details>

## Host differences at publication

A Windows command line has a length limit. The checked input inventory keeps
the kernel inspection order explicit. A directory handle with delete access
can also prevent rollback on Windows. Recovery uses a verified handle suitable
for the rename before cleanup.

On Linux a retained directory keeps a path attached to the object the build
opened. On a Windows drive mounted in WSL, a required no-replace rename can
fail. For the Linux SDK there, use the Windows installer after WSL verifies
the candidate. See [Host builds](Host-Builds#build-and-test-the-sdk).

<details>
<summary>Original decisions 0384-0389</summary>

- [0384](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0384-add-typed-iso-pattern-publication-to-cupidbuild.md) Add typed ISO pattern publication to CupidBuild
- [0385](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0385-restore-windows-candidates-through-a-retained-directory-bridge.md) Restore Windows candidates through a retained directory bridge
- [0386](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0386-transfer-iso-pattern-publication-to-cupidbuild.md) Transfer ISO pattern publication to CupidBuild
- [0387](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0387-keep-windows-kernel-inspection-within-the-command-line-limit.md) Keep Windows kernel inspection within the command-line limit
- [0388](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0388-keep-drvfs-publication-with-explicit-recovery-limits.md) Keep DrvFS publication with explicit recovery limits
- [0389](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0389-use-the-pinned-proc-directory-for-anonymous-tool-launches.md) Use the pinned proc directory for anonymous tool launches

</details>

## Close the compiler inputs

Kernel jobs use a per-source input table and a compiler profile. Doom has a
filtered source discovery step. Generated installation tables need the source
bytes and the headers used to compile them. Freezing only the primary file
would leave includes free to change mid-build.

After editing a header, check the selected closure and the generated profile.
Changing a shared header can invalidate many objects. A new include that only
works in an ordinary host compiler may be missing from the checked inputs.

<details>
<summary>Original decisions 0390-0398</summary>

- [0390](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0390-compile-closed-kernel-inputs-with-cupidbuild.md) Compile closed kernel inputs with CupidBuild
- [0391](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0391-prove-closed-compilation-across-bootstrap-generations.md) Prove closed compilation across bootstrap generations
- [0392](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0392-capture-every-kernel-profile-closure.md) Capture every kernel-profile closure
- [0393](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0393-adopt-closed-kernel-compilation-in-make.md) Adopt closed kernel compilation in Make
- [0394](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0394-compile-doom-with-filtered-discovery.md) Compile Doom with filtered discovery
- [0395](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0395-prove-doom-compilation-before-seed-refresh.md) Prove Doom compilation before refreshing the seed pair
- [0396](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0396-adopt-checked-doom-compilation-in-make.md) Adopt checked Doom compilation in Make
- [0397](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0397-capture-generated-installation-sources-in-cupidbuild.md) Capture generated installation sources in CupidBuild
- [0398](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0398-initialize-only-matching-x86-decoder-candidates.md) Initialize matching x86 decoder candidates

</details>

## Separate policy checks from compilation

A reviewed seed, artifact limits and the user syscall layout each have their
own evidence. A stored result is useful only while its release, job and
observed inputs still match. A changed manifest requires a new check even if
the executable names look familiar.

Use `make verify-bootstrap-seed` for the seed sets and `make
verify-artifact-sizes` for the built products. The source inventory identifies
the files a stage saw. Adjacent request records identify the job and producer.
Keep a failed stage for comparison and use a fresh destination for the next
run.

<details>
<summary>Original decisions 0399-0418</summary>

- [0399](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0399-extract-reusable-artifact-and-seed-validation.md) Extract reusable artifact and seed validation
- [0400](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0400-share-seed-manifest-and-release-validation.md) Share seed manifest and release validation
- [0401](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0401-retain-read-only-filesystem-observations.md) Retain read-only filesystem observations
- [0402](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0402-capture-reviewed-seed-release-identities.md) Capture reviewed seed release identities
- [0404](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0404-assemble-definition-conditionals.md) Assemble definition conditionals
- [0405](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0405-bound-doom-music-production-per-call.md) Bound Doom music production per call
- [0406](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0406-use-utf8-at-windows-tool-boundaries.md) Use UTF-8 at Windows tool boundaries
- [0407](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0407-bind-the-conditional-assembly-seed-parent.md) Bind the conditional-assembly seed parent
- [0408](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0408-verify-artifact-sizes-through-retained-observations.md) Verify artifact sizes through retained observations
- [0409](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0409-preserve-configurable-user-output-paths.md) Preserve configurable user-output paths
- [0410](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0410-carry-exact-long-path-bootstrap-profiles.md) Carry exact long-path bootstrap profiles
- [0411](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0411-validate-new-seed-parents-through-explicit-releases.md) Validate new seed parents through explicit releases
- [0412](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0412-cupidc-block-static-assertions.md) CupidC block-scope static assertions
- [0413](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0413-share-syscall-abi-validation-with-cupidbuild.md) Share syscall ABI validation with CupidBuild
- [0414](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0414-qualify-native-abi-behavior-in-both-stage-matrices.md) Qualify native ABI behavior in both stage matrices
- [0415](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0415-validate-artifact-policy-from-reviewed-seed-observations.md) Validate artifact policy from reviewed seed observations
- [0416](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0416-carry-authorized-linux-plans-into-behavior-fixtures.md) Carry authorized Linux plans into behavior fixtures
- [0417](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0417-pass-captured-seed-facts-to-toolchain-publication-policy.md) Pass captured seed facts to Toolchain publication policy
- [0418](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0418-reuse-reviewed-seed-tools-for-sdk-behavior.md) Reuse reviewed seed tools for SDK behavior

</details>

[Decision guide](Bootstrap-history)
