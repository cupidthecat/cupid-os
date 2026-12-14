# How CupidBuild publishes disks and ISOs

For filesystem and build developers. For the commands that carry edits to the next disk, see [Work disks](Work-disks). This page follows the data through a publication.

## Capture the ISO inputs

An ISO request contains a directory inventory and the bytes for each member.
Seeing a path is not enough. The producer needs the right kind of entry, the
original spelling and the selected contents. The verifier reads the resulting
image against the captured inventory. Directory layout, file contents and
padding all matter.

An observer records what the producer saw, including a path that was absent.
It stays live through the final checks. If an optional file appears during a
build, directory membership can change the result even when every file already
read has the same digest.

<details>
<summary>Original decisions 0420-0432</summary>

- [0420](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0420-validate-captured-iso-inventories-before-native-publication.md) Validate captured ISO inventories before native publication
- [0421](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0421-observe-file-or-directory-kind-through-retained-handles.md) Observe file or directory kind through retained handles
- [0422](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0422-check-complete-captured-iso-images-independently.md) Check complete captured ISO images independently
- [0423](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0423-capture-complete-iso-inputs-through-retained-observers.md) Capture complete ISO inputs through retained observers
- [0424](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0424-transport-complete-iso-requests-in-bounded-bundles.md) Transport complete ISO requests in bounded bundles
- [0425](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0425-scan-fat16-free-clusters-by-sector.md) Scan FAT16 free clusters by sector
- [0426](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0426-admit-iso-bundle-seed-plans-through-explicit-releases.md) Admit ISO bundle seed plans through explicit releases
- [0427](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0427-retain-complete-iso-transaction-inputs.md) Retain complete ISO transaction inputs
- [0428](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0428-bind-retained-observers-to-publication-boundaries.md) Bind retained observers to publication boundaries
- [0429](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0429-retain-explicit-private-input-capacity.md) Retain an explicit private-input capacity
- [0430](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0430-publish-complete-iso-images-through-retained-transactions.md) Publish complete ISO images through retained transactions
- [0431](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0431-carry-reviewed-releases-through-sdk-publication.md) Carry reviewed releases through SDK publication
- [0432](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0432-hand-off-qualified-iso-and-abi-recipes.md) Hand off qualified ISO and ABI recipes

</details>

## Preserve a FAT16 volume

The boot area and the volume have different jobs. The bootloader and flat
kernel occupy the prefix. The FAT volume holds the staged files. When the
publisher reuses an image it must preserve unrelated files and check the
requested geometry. A template alone cannot establish that the filesystem is
intact.

A file can exceed the space available for one host buffer. The image path uses
bounded reads, wide positions and incremental hashing. Compare a whole-file
digest only after checking the expected length. A short read cannot stand in
for a zero-filled tail.

<details>
<summary>Original decisions 0433-0439</summary>

- [0433](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0433-stage-fat16-files-through-bounded-sector-io.md) Stage FAT16 files through bounded sector I/O
- [0434](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0434-compose-preserved-disk-images-through-bounded-source-views.md) Compose preserved disk images through bounded source views
- [0435](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0435-add-signed-wide-seeks-to-the-hosted-runtime.md) Add signed wide seeks to the hosted runtime
- [0436](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0436-stream-retained-file-observations-in-bounded-blocks.md) Stream retained file observations in bounded blocks
- [0437](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0437-hash-guarded-transaction-files-with-bounded-memory.md) Hash guarded transaction files with bounded memory
- [0438](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0438-carry-bounded-disk-foundations-in-source-plans.md) Carry bounded disk foundations in source plans
- [0439](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0439-bound-large-candidate-publication-explicitly.md) Bound large candidate publication explicitly

</details>

## Make a faster path prove the same result

Small emitter changes affect the tools that build the image. A rotation can
use one machine instruction only when the operand widths and shift count
justify it. A load can bypass a temporary stack transfer only when the value,
addressing and stack effect agree.

The publisher has a similar constraint. Create a private candidate with the
transaction's writer so recovery knows which file it owns. A file with the
right bytes but the wrong publication role cannot replace the output.

<details>
<summary>Original decisions 0440-0448</summary>

- [0440](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0440-fold-pure-unsigned-rotate-leaves.md) Fold pure unsigned rotate leaves
- [0441](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0441-fold-validated-frame-address-load-spans.md) Fold validated frame address and load spans
- [0442](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0442-fold-calls-to-proven-static-rotate-helpers.md) Fold calls to proven static rotate helpers
- [0443](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0443-fold-validated-immediate-rotate-call-spans.md) Fold validated immediate rotate-call spans
- [0444](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0444-fold-proven-scalar-load-stack-transfers.md) Fold proven scalar-load stack transfers
- [0445](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0445-pass-reviewed-behavior-context-to-public-bootstraps.md) Pass reviewed behavior context to public bootstraps
- [0446](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0446-carry-qualified-scalar-emitter-seeds.md) Carry qualified scalar-emitter seeds
- [0448](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0448-write-candidates-through-owned-wide-stores.md) Write candidates through owned wide stores

</details>

## Read exactly the requested input

A byte with value 255 must survive a hosted read. The end-of-file sentinel
needs a distinct representation. Wide seeks must preserve the sign of a
relative offset. Windows network shares also have a root of their own.
Resolving a file relative to a drive can select the wrong directory.

Keep the original request alongside any resolved path. Several jobs may use
the same input bytes. Reusing a read is safe only while every original request
still resolves to the captured file and the tool's limits permit it.

<details>
<summary>Original decisions 0450-0460</summary>

- [0450](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0450-provide-standard-hosted-putchar.md) Provide standard hosted putchar
- [0451](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0451-convert-hosted-unsigned-integers-and-read-lines.md) Convert hosted unsigned integers and read lines
- [0452](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0452-retain-authorized-external-disk-stages.md) Retain authorized external disk stages
- [0453](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0453-compute-wide-integer-mutations-before-narrow-stores.md) Compute wide integer mutations before narrow stores
- [0454](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0454-open-retained-windows-unc-share-roots.md) Open retained Windows UNC share roots
- [0455](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0455-own-native-image-option-interpretation.md) Own native image option interpretation
- [0456](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0456-retain-native-image-input-discovery.md) Retain native image input discovery
- [0457](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0457-capture-required-disk-files-through-retained-observers.md) Capture required disk files through retained observers
- [0458](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0458-read-hosted-bytes-through-fgetc-and-getchar.md) Read hosted bytes through fgetc and getchar
- [0459](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0459-coalesce-required-frozen-input-revalidation.md) Coalesce required frozen-input revalidation
- [0460](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0460-retain-distinct-image-input-capacity.md) Retain distinct image input capacity

</details>

## Distinguish optional files from failed reads

An optional file can be absent. A path that exists but cannot be read is a
different result. If discovery chooses between several possible names, retain
the reasons it chose that one. An earlier candidate appearing later can change
the selection.

A retained stream keeps the bytes attached to an open file. A path check asks
whether the name still reaches it. A directory check asks whether the same
choices are available. Checking a group before and after capture avoids
treating a mixture of two directory states as one snapshot.

<details>
<summary>Original decisions 0461-0470</summary>

- [0461](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0461-manage-hosted-heap-regions-and-free-blocks.md) Manage hosted heap regions and free blocks
- [0462](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0462-retain-optional-source-file-selections.md) Retain optional source-file selections
- [0463](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0463-retain-image-stage-missing-path-semantics.md) Retain image-stage missing-path semantics
- [0464](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0464-separate-source-selection-from-publication-custody.md) Separate source selection from publication custody
- [0465](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0465-bracket-retained-file-group-capture-with-complete-validation.md) Bracket retained file group capture with complete validation
- [0466](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0466-bracket-retained-path-observation-with-complete-validation.md) Bracket retained path observation with complete validation
- [0467](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0467-group-original-file-requests-without-weakening-retained-custody.md) Group original file requests without weakening retained custody
- [0468](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0468-group-temporary-source-selection-under-its-existing-custody-rules.md) Group temporary source selection under its existing custody rules
- [0469](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0469-capture-initial-leaf-kind-and-metadata-from-the-same-handle.md) Capture initial leaf kind and metadata from the same handle
- [0470](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0470-allocate-windows-full-path-output-without-an-initial-clear.md) Allocate Windows full-path output without an initial clear

</details>

## Know when a worker has finished

A worker may return from its callback before the platform adapter has finished
reading its descriptor. The completion marker belongs after that last read. A
failed wait alone gives the caller no permission to release the worker's
storage.

The Windows observer experiment has an explicit import profile. Adding a
thread entry to all builds would change existing PE import lists and plan
digests. A thread-safe allocator does not make every shared file or process
adapter safe to use concurrently.

<details>
<summary>Original decisions 0471-0479</summary>

- [0471](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0471-select-the-host-native-seed-for-kernel-frontier-verification.md) Select the host-native seed for kernel frontier verification
- [0472](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0472-use-declared-halfword-storage-in-private-cupidc.md) Use declared halfword storage in private CupidC
- [0473](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0473-share-saved-raw-map-parsing-between-cupiddis-adapters.md) Share saved raw-map parsing between CupidDis adapters
- [0474](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0474-lower-private-object-pointer-difference.md) Lower private object-pointer difference
- [0475](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0475-update-private-derived-integer-lvalues.md) Update private derived integer lvalues
- [0476](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0476-enable-hosted-heap-serialization-before-worker-start.md) Enable hosted heap serialization before worker start
- [0477](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0477-publish-worker-completion-after-callback-return.md) Publish worker completion after callback return
- [0478](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0478-bind-observer-workers-to-an-explicit-windows-profile.md) Bind observer workers to an explicit Windows profile
- [0479](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr/0479-address-flexible-members-without-completing-the-array.md) Address flexible members without completing the array

</details>

[Decision guide](Bootstrap-history)
