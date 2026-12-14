# How the guest runs build jobs

For developers changing the installed build. Start with [Rebuild Cupid OS](Rebuild-Cupid-OS) for a complete plan or open 21PLAN.CTXT in Notepad for a small one.

## Start the compiler without a host

The freestanding engine separates compilation from process startup. A platform
adapter supplies storage, file access and diagnostics. The ELF planner checks
ordered load segments, bounds and executable entry bytes before installation.
It clears the image span, copies file bytes and leaves the remaining memory
zeroed.

A process needs more than an entry address. Its initial stack has to look like
a normal i386 call. The standalone worker gets a separate 30-34 MiB address
range and a 2 MiB stack. Allocations belong to the running worker. The reaper
can reclaim outstanding blocks once no CPU is executing it.

<details>
<summary>Original decisions 0480-0485</summary>

- [0480](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0480-build-the-stage-compiler-before-its-peers.md) Build the stage compiler before its peers
- [0481](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0481-build-the-freestanding-cupidc-engine.md) Build CupidC as a freestanding ELF module
- [0482](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0482-plan-compiler-engine-loads-before-copying.md) Plan compiler engine loads before copying
- [0483](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0483-align-new-process-entry-stacks.md) Align new process entry stacks
- [0484](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0484-build-cupidc-as-a-standalone-guest-program.md) Build CupidC as a standalone guest program
- [0485](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0485-lease-an-arena-for-the-compiler-worker.md) Lease an arena for the compiler worker

</details>

## Link the same objects on either side

The guest linker consumes the same ordered objects as the host. Include
read-only data from assembly as well as executable sections. A successful
first link gives the symbol generator an address for each definition. The
symbol object belongs in the second link. Compare the two hosts at the first
differing object before blaming the final flat file.

Workers reuse released blocks and clear arena bytes on allocation. The
instruction lookup initializes matching candidates. These changes reduce
repeated work across a long plan while preserving the result of an individual
job.

<details>
<summary>Original decisions 0486-0494</summary>

- [0486](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0486-run-cupidld-as-a-guest-worker.md) Run CupidLD as a guest worker
- [0487](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0487-allocate-cupidasm-read-only-data.md) Allocate CupidASM read-only data
- [0488](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0488-reuse-released-guest-tool-blocks.md) Reuse released guest tool blocks
- [0489](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0489-initialize-matching-x86-encoder-candidates.md) Initialize matching x86 encoder candidates
- [0490](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0490-clear-arena-bytes-when-allocated.md) Clear arena bytes when allocated
- [0491](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0491-allow-time-for-ehci-halt-proof.md) Allow time for EHCI halt proof
- [0492](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0492-flatten-elf-images-in-cupid-os.md) Flatten ELF images in Cupid OS
- [0493](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0493-link-the-kernel-in-cupid-os.md) Link the kernel in Cupid OS
- [0494](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0494-generate-kernel-symbols-in-cupid-os.md) Generate kernel symbols in Cupid OS

</details>

## Write a disk without a second full copy

The guest can build a bootable prefix or a complete image. For a release, keep
the ISO and WAD on /disk and provide their destination names in the staging
list. The FAT writer synchronizes a new chain before changing the directory.
Its allocation scan resumes where the previous reservation finished.

The serial log can pause during a HomeFS save. Look for progress in the flush
records and check free disk space. See [Runtime behavior](Runtime-behavior)
for the difference between a large allocation, a slow write and a stalled
device.

<details>
<summary>Original decisions 0495-0500</summary>

- [0495](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0495-sync-fat-data-before-publishing-the-directory.md) Sync FAT data before publishing the directory
- [0496](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0496-skip-rechecks-for-increasing-initializer-selectors.md) Skip rechecks for increasing initializer selectors
- [0497](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0497-build-the-disk-template-in-cupid-os.md) Build the disk template in Cupid OS
- [0498](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0498-carry-compiler-profiles-in-guest-jobs.md) Carry compiler profiles in guest jobs
- [0499](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0499-space-periodic-block-cache-flushes.md) Space periodic block-cache flushes
- [0500](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0500-resume-fat16-allocation-within-a-file.md) Resume FAT16 allocation within a file

</details>

## Resolve the plan and its jobs

The editable worker reads cupidbuild.job in the current directory, with a
fallback under /home. A dedicated read-only entry uses /plan/cupidbuild.job
and confines requests to /plan/jobs/. Missing media must stop that entry.
Falling back to someone's editable plan would build different inputs.

Write operation and job lines in pairs. A compile-list shares options up to
the sources line. An asset-list shares a wrapping mode and asset directory.
Both continue with source and output pairs. The worker checks the list first,
then publishes one item at a time. Earlier files can survive a later compiler
error.

<details>
<summary>Original decisions 0501-0506</summary>

- [0501](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0501-run-guest-build-plans-from-read-only-media.md) Run guest build plans from read-only media
- [0502](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0502-run-the-kernel-build-sequence-in-guest-cupidbuild.md) Run the kernel build sequence in guest CupidBuild
- [0503](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0503-run-guest-object-lists-with-shared-settings.md) Run guest object lists with shared settings
- [0504](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0504-build-from-an-installed-guest-source-tree.md) Build from an installed guest source tree
- [0505](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0505-run-a-plan-from-the-guest-project-directory.md) Run a plan from the guest project directory
- [0506](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0506-keep-guest-kernel-products-in-the-project.md) Keep guest kernel products in the project

</details>

## Keep the installed checkout editable

A mkdir step takes a project-relative directory. Create parents first. In a
compiler request, root . selects the project directory. An include such as
/kernel/... can be a logical compiler name inside that root. Consult
bootstrap/host/source-paths.txt before looking for that path at the VFS root.

The kernel layout lists source roles in link order. The project groups work by
profile and keeps the final link order intact. Use objects tmp to save HomeFS
writes. Omit it when you need to inspect objects after reboot. The user plan
has its own output directory.

<details>
<summary>Original decisions 0507-0513</summary>

- [0507](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0507-create-output-directories-from-guest-plans.md) Create output directories from guest plans
- [0508](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0508-resolve-build-job-directories-from-the-project.md) Resolve build job directories from the project
- [0509](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0509-plan-the-kernel-from-the-installed-source-layout.md) Plan the kernel from the installed source layout
- [0510](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0510-stream-homefs-snapshots-to-fat16.md) Stream HomeFS snapshots to FAT16
- [0511](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0511-store-large-homefs-files-in-blocks.md) Store large HomeFS files in blocks
- [0512](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0512-build-user-executables-from-a-guest-project.md) Build user executables from a guest project
- [0513](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0513-use-cc-for-retained-c-sources.md) Use .cc for retained C sources

</details>

## Compare guest and hosted workers

A guest build can check products with CupidDis. A hosted SDK generation also
checks platform startup code, imports and the manifest author. A Linux worker
that emits a good object tells you nothing about whether a Windows executable
imports the right procedures.

The SDK producer captures the files and writes the manifest from those
observations. Independent verification reads the outputs and compares the
recorded inputs. The shell preprocessor separately requires each file to close
its own conditional groups. A header cannot finish an open conditional in its
includer.

<details>
<summary>Original decisions 0514-0524</summary>

- [0514](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0514-run-windows-sdk-generations-with-cupidbuild.md) Run Windows SDK generations with CupidBuild
- [0516](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0516-inspect-guest-build-products-with-cupiddis.md) Inspect guest build products with CupidDis
- [0517](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0517-stream-sdk-stage-files-into-the-author-request.md) Stream SDK stage files into the author request
- [0518](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0518-build-the-sdk-manifest-author-in-cupidbuild.md) Build the SDK manifest author in CupidBuild
- [0519](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0519-select-cupid-language-mode-in-guest-compiler-jobs.md) Select Cupid language mode in guest compiler jobs
- [0520](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0520-build-the-windows-sdk-manifest-author-in-cupidbuild.md) Build the Windows SDK manifest author in CupidBuild
- [0521](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0521-keep-shell-compiler-conditionals-in-one-file.md) Keep shell compiler conditionals in one file
- [0522](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0522-capture-sdk-author-observations-in-cupidbuild.md) Capture SDK author observations in CupidBuild
- [0523](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0523-run-the-linux-sdk-manifest-author-in-cupidbuild.md) Run the Linux SDK manifest author in CupidBuild
- [0524](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0524-run-the-windows-sdk-manifest-author-in-cupidbuild.md) Run the Windows SDK manifest author in CupidBuild

</details>

[Decision guide](Bootstrap-history)
