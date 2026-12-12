# Cupid Toolchain capability matrix

## Shell compiler source and pointer fields

A saved CupidC ELF can call the REPL while it owns its image lease.
Shell JIT and REPL code use a separate memory region.
[JIT and saved image regions](../adr/0531-separate-shell-jit-from-saved-cupidc-images.md)

The parser reads the cached token kind for lookahead checks that need
only the kind. This reduces the fixed REPL parser frame by 15,840 bytes.
[Token lookahead](../adr/0533-read-token-kinds-without-copying-lookahead.md)

The private JIT and AOT preprocessor handles `#undef` across includes.
It rejects malformed operands, embedded null bytes and incomplete reads.
The parser accepts writes through indexed pointer fields such as
`text->data[text->length] = 0` in the line editor. Object size determines
the stride. Indexing a scalar or a void pointer produces a diagnostic.
Plain and compound stores and postfix updates also work through indexed
scalar pointers returned by functions, methods and typed callbacks.
[Indexed call results](../adr/0545-mutate-indexed-shell-call-results.md)

Runtime subscripts accept signed and unsigned integers through 64 bits.
The parser rejects floating-point and pointer indices in reads and stores.
Each index runs once, including in array rows, record fields and indexed
call results. Named halfword pointers use a two-byte stride for reads,
stores and updates.
[Halfword pointer stores](../adr/0548-scale-named-halfword-pointer-stores.md)

Shell CupidC accepts nested or flat arithmetic lists through three
dimensions. It infers the outer bound and accepts strings for character
rows. Automatic elements use runtime expressions. Static elements use
the scalar constant grammar. Both logical operators short-circuit on
integer, floating and pointer operands.
[Shell array initialization and logical expressions](../adr/0551-initialize-shell-array-rows.md)

The shell compiler keeps source after the matching `#exe` brace in both
modes. JIT runs the block once before entry. AOT skips its body and keeps
its line breaks. An unclosed block fails in the file that opened it.

## Freestanding C11 initializers

A source build of CupidC initializes named bit-fields in automatic
records, including records in arrays. The field and its storage unit
must both use four-byte integers. Volatile and atomic aggregates remain
unsupported here. The checked seed has the earlier initializer rules.
[Bit-field stores and callback test](../adr/0554-initialize-automatic-bit-fields.md)

## Guest user projects

CupidBuild can compile a list of sources and link their objects under the
current project directory. The installed user project uses this to build
the standalone `cat`, `hello` and `ls` executables with one command.
[Guest project paths](../adr/0512-build-user-executables-from-a-guest-project.md)

The work disk includes a second project for the toolchain. It builds 29
objects and six guest executables. The Linux worker matched the host
products and preserved all six executables across two malformed compile
lists. Cupid OS also rebuilt standalone CupidDis from the source ISO.
CupidBuild and the standalone worker can save ELF32, CupidLD PE32 and flat
16- or 32-bit reports to guest files.
[Guest toolchain project](FREESTANDING-COMPILER-ENGINE.md#rebuild-the-guest-tools-from-the-work-disk)

## Source-owner producer integration, 2026-11-08

Current plans include the source-owner modules and exact Windows worker
profile. CupidC supports their flexible-array member access; stages build
and validate that compiler before compiling peers. Both stage-two builds and
all four native/checked owner caller selections pass. Fresh lifetime and all
twelve capacity cases pass. The installed-seed image passes its exact artifact
and four-CPU boot checks. Named preparations match stages three and four.
The C reader checks the complete owner plan and worker profiles through an
explicit release; native and checked reader regressions pass on both hosts.
Refreshed full qualification and replacement-tool consumers remain required before seed adoption.
See the [integration record](SOURCE-OWNER-INTEGRATION.md).

## Private source-owner worker qualification, 2026-11-08

The combined worker/heap candidate passes all 3,630 observer API calls, 340
legacy and 48 alias methods, preserving twelve declared skips. Complete-owner
lifetime controls and all twelve 4,096-input capacity cases pass, together with
creation/wait/close failures and deterministic payload/metadata drift. This
qualifies the private API candidate. The later integration above carries its
modules and Windows profile; publisher authority and seed adoption remain open.
At this private checkpoint the producer drivers retained their existing profiles.
See the [qualification](SOURCE-OWNER-WORKERS.md)
and [profile record](OBSERVER-WORKER-PROFILE.md).

## Hosted heap threading mode, 2026-11-08

Source head can enable heap serialization before starting workers. Existing
allocator and runtime contracts cover both modes on both hosts; Windows adds
checked callback, concurrent payload and overlap controls. Other runtime
services and installed seeds retain their existing scope. The private complete
owner now passes its 4,096-parent UNC capacity case within sixty seconds;
source-owner integration and image publication remain open. See the
[qualification record](HOSTED-HEAP-THREADS.md).

## Wide shell integers, 2026-12-05

Shell JIT and AOT support eight-byte integer objects and cdecl calls.
The core expression path covers decimal and hexadecimal literals, integer
casts, addition, subtraction, multiplication, bitwise operations, shifts,
comparisons and conditional selection. Division and remainder use the
usual integer conversions. Compound assignment and increment or decrement
evaluate the destination once and keep its declared width. Class methods
receive both result words. Conversions to and from `float` and `double`
work in casts, initializers, assignments, fixed calls and returns. Mixed
arithmetic, comparisons, conditional arms and arithmetic compound
assignments use the floating width. Vector constructors convert each lane.
Constant expressions keep their width and signedness through array
bounds, enumerators, static integer lists, file-scope scalar
initializers and case labels. Switch dispatch compares both words of
wide selectors and preserves fallthrough and loop exits.
[ADR 0530](../adr/0530-keep-wide-constants-in-shell-cupidc.md)
[ADR 0527](../adr/0527-use-eight-byte-integers-in-shell-cupidc.md) · [ADR 0528](../adr/0528-divide-and-update-wide-integers-in-shell-cupidc.md) · [ADR 0529](../adr/0529-convert-wide-shell-integers-and-floating-values.md)

## Private integer updates, 2026-11-08

The private compiler supports byte, halfword and word increment
and decrement through pointers, arrays and record fields. Both hosts pass 528
compiler/smoke methods and the complete 156-source checks. The normal image
matches all 428 objects and sixteen exact artifact sizes. Four-CPU installed
JIT and external AOT checks pass, with the source image unchanged. See the
[capability record](PRIVATE-INTEGER-UPDATES.md).

## Private pointer difference, 2026-11-08

Source head supports compatible complete object-pointer subtraction with signed
element counts, once-only evaluation and incompatible-referent diagnostics.
Windows and Linux pass all 520 compiler and smoke-runner methods and the
156-source checks under their original timeout. An earlier Windows image
passes sixteen exact artifact checks and a four-CPU signed-distance probe.
The installed Feature 23 demo passes JIT and external AOT checks in the final
four-CPU guest, after a complete normal image build. See [the record](PRIVATE-POINTER-DIFFERENCE.md)
for measured scope and retained failures.

## Private VFS and swap call signatures, 2026-10-11

Private CupidC now publishes fixed native signatures for eight VFS calls and
all five swap calls. Arguments convert to their declared four-byte lanes;
floating descriptors, flags, sizes and handles can no longer shift later
arguments. JIT and AOT cases check exact stack words, result channels and
useful arity and type errors. The guest ISO and swap programs exercise the
real storage bindings.

Both complete host builds and normal-root acceptance pass. All 429 objects,
four linked products, six user products and every byte of the 209,715,200-byte
image agree. Each host also passes the complete 28-command runtime frontier.
The manual has 86,475 bytes. Normal ownership remains 449 CupidBuild actions
and three Python coordinators; installed seeds are unchanged.

[The storage record](PRIVATE-STORAGE-BINDINGS.md) contains the paired builds, guest probes and measured sizes.
[The verification record](VERIFICATION-RELEASE-FIXTURES.md) records the separate conditional-count, compatibility-policy and release-fixture repairs. That projection changes one hosted producer input and does not promote a seed.

## Complete input owner capacity follow-up, 2026-10-11

Fresh Windows flat calls pass for native and Cupid-built callers on drive and
UNC paths. Both distinct-parent drive calls pass; both distinct-parent UNC
calls reach the original sixty-second deadline. The complete owner remains
outside accepted native image discovery and publication.

Native diagnosis attributes all 39,243 measured metadata queries in a
512-parent caller. Whole-observer revalidation contributes 20,748 queries.
`FileStatInformation` rejects UNC queries. `FileAllInformation` returns the
tested fields but takes longer. Source, custody checks and capacity bounds
retain their contracts. Normal ownership remains 449 CupidBuild actions and
three Python coordinators.

[The follow-up record](NATIVE-OWNER-CAPACITY-FOLLOWUP.md) preserves every capacity result and rejected experiment.

## Windows full-path storage manual acceptance, 2026-10-11

The OS manual records the Windows full-path output allocation and its bounded
conversion, errors and cleanup. Dirty-storage tests and the allocation's source
acceptance retain their measured scope. Complete native input ownership and
publication remain open.

Both complete host builds and normal-root verification pass. All 429 objects,
four linked products, six user products and every byte of the 209,715,200-byte
image agree. All six strict four-CPU boots, sixteen exact artifact gates per
build and seventeen root artifact-policy methods pass.

The manual grows by 1,168 bytes to 84,889 bytes. The
raw kernel grows by 1,168 bytes to 9,314,136 bytes.
Raw-kernel and manual growth agree exactly. The raw-kernel and pass-one ELF exact policy rows change.
Only the embedded manual object changes; the other 428 objects retain their preceding bytes. Normal ownership remains 449 CupidBuild actions and three
Python coordinators. The 99 producer inputs and installed seeds retain their
allocation acceptance bytes.

[The acceptance record](FULLPATH-STORAGE-MANUAL.md) contains measured sizes and complete paired and root receipts.

## Windows full-path output storage, 2026-10-11

The Windows UTF-8 adapter built by CupidC allocates its full-path output
without an initial 65,536-byte clear. The API fills the same bounded buffer
before conversion. Length checks, errors, cleanup and source custody keep
their contracts. Dirty-storage and failure tests pass on both hosts.

Normal-root verification passes all sixteen artifact gates and both strict
four-CPU boots. All 429 objects, four linked products, six user products and
the complete 209,715,200-byte image match the preceding acceptance.
Installed execution seeds are unchanged. Normal ownership remains at
449 CupidBuild actions and three Python coordinators. Complete native input ownership and publication remain open.

[The acceptance record](NATIVE-FULLPATH-STORAGE.md) contains the measurements and preserved failures.

## Initial leaf metadata manual acceptance, 2026-10-11

The OS manual records initial source-leaf kind and metadata capture from one
opened handle. Later path bindings, root and parent validation, payload
custody and provisional callbacks retain their existing contracts. Both host
builds and normal root verification pass. Independent review compares all
429 whole objects, four linked products, six user products and every byte of
the 209,715,200-byte image.
All six strict SMP boots, sixteen exact artifact gates per build and seventeen
root artifact-policy methods pass.

The manual grows by 1,391 bytes to 83,721 bytes. The raw
kernel grows by 1,392 bytes to 9,312,968 bytes.
Layout padding grows by 1 byte. Only the raw-kernel exact policy row changes.
Only the embedded manual object changes; the other 428 objects retain their preceding bytes.
The held metadata-reuse component keeps `53041192` and its original manual
and policy. Complete native input ownership and publication remain open. Normal
ownership stays at 449 CupidBuild actions and three Python coordinators.

[The acceptance record](KIND-METADATA-MANUAL.md) contains measured sizes and complete paired and root receipts.

## Initial source leaf metadata reuse, 2026-10-11

The held source observer captures an unknown leaf's kind and first metadata
snapshot from the same opened handle. Ordinary walking and grouped path-kind
capture use that snapshot when retaining the leaf. Later path bindings, parent
and root checks, payload custody and provisional callbacks keep their contracts.

Both complete repository replays pass all 3,630 existing outcomes, with 99
strict checks and 23 whole portable object pairs. Four unchanged-copy controls
pass and 152 altered-evidence controls reject. Eleven malformed-patch or
invalid-output controls reject before compiler or runtime commands.

Three native-reference comparisons, covering six calls, record 1,030 fewer
initial metadata helper reads for 512 staged inputs. Two Windows namespace
comparisons, covering four native calls, also record 1,030 fewer direct
handle-information calls, while sixteen other instrumented API counters
retain their values. These counters cover specific modules and call sites.
They do not establish complete platform work or a capacity speedup.

The separate private complete owner passes 236 lifetime processes and all 192
existing selection-group cases. Four Linux capacity calls and four Windows
drive calls pass; four Windows UNC calls reach their original sixty-second
deadline. The cause remains unproven, and the complete owner stays outside the
held component. Normal ownership remains 449 CupidBuild actions and three
Python coordinators. The component captures the 82,330-byte manual and
9,311,576-byte raw kernel at `53041192`.

[The component record](NATIVE-KIND-METADATA.md) contains the complete receipts and preserved failures.

## Source selection group manual acceptance, 2026-10-11

The OS manual records temporary source selection observation groups, their
optional-source validation profile, provisional callbacks and permanent
publication-borrowing rejection. Both complete host builds and normal-root
acceptance pass. Independent review compares all 429 whole objects, four linked
products, six user products and every byte of the 209,715,200-byte image.
All six strict SMP boots, sixteen exact artifact gates per build and seventeen
root artifact-policy methods pass.

The manual grows by 2,219 bytes to 82,330 bytes. The raw
kernel grows by 2,220 bytes to 9,311,576 bytes.
Layout padding grows by 1 byte. 3 measured kernel policy rows change.
Only the embedded manual object changes; the other 428 objects retain their preceding bytes.
The held source selection group keeps `f64b6382` and its original manual and
policy. Complete native input ownership and publication remain open. Normal
ownership stays at 449 CupidBuild actions and three Python coordinators.

[The acceptance record](SOURCE-SELECTION-GROUP-MANUAL.md) contains measured sizes and complete paired and root receipts.

## Temporary source selection observation groups, 2026-10-11

The held host API captures source path kinds through a temporary selection
observer. Selection validation brackets capture; source-root identity follows
the optional selection contract, while captured descendants and leaves retain
their existing checks. The ordinary path group keeps full root metadata.
Temporary selectors permanently reject publication borrowing.

Both complete repository replays pass 192 new cases and all 3,438 preceding
outcomes, with 99 strict checks and 23 whole object pairs. Independent review
rereads every whole product and runtime stream. Four unchanged-copy controls
pass; 152 altered-evidence controls reject. Eleven patch and output preflights
reject before compiler or runtime calls.

Separate private owner probes pass six flat capacity calls and 236 lifetime
processes. A temporary-observer release change fixes the 4,096-parent Linux
descriptor failure under the original bounds, but a native Windows UNC timeout
remains preserved and complete owner qualification stays open. Neither owner
implementation is included in the held component patch.

The 99 producer inputs, fifteen installed seeds and three Python coordinators
retain their ownership. Normal ownership remains 449 CupidBuild actions across
452 transforms. This component keeps the accepted 80,111-byte manual and
9,309,356-byte raw kernel at `f64b6382`.

[The component record](NATIVE-SOURCE-SELECTION-GROUP.md) carries the held patch, portable receipts and preserved failures.

## Original file-request group manual acceptance, 2026-10-11

The OS manual records retained original file-request binding groups, parent
validation modes, provisional callbacks and caller root and payload custody.
Both complete host builds and normal-root acceptance pass. Independent review
compares all 429 whole objects, four linked products, six user products and
every byte of the 209,715,200-byte image. All six strict SMP boots, sixteen
exact artifact gates per build and seventeen root artifact-policy methods pass.

The manual grows by 2,309 bytes to 80,111 bytes. The raw
kernel grows by 2,308 bytes to 9,309,356 bytes.
Layout padding shrinks by 1 byte. Only the raw-kernel exact policy row changes.
Only the embedded manual object changes; the other 428 objects retain their
preceding bytes. The held file-request replay keeps `29929d49` and its original
manual and policy. Complete native input ownership and publication remain open.
Normal ownership stays at 449 CupidBuild actions and three Python coordinators.

The [acceptance record](FILE-REQUEST-GROUP-MANUAL.md) carries the measured sizes and complete paired and root receipts.

## Retained original file-request binding groups, 2026-10-11

The held host API groups file-binding metadata checks by original parent
spelling. It retains both parent resolutions, captured parent identities and
fresh no-follow file checks before and after each callback. Complete root and
payload validation remains the caller's responsibility. Callback results stay
provisional; failure poisons the observer. Directory metadata reuse removes
duplicate stats from the same resolution handles.

Both complete repository replays pass 210 new cases and all 3,228 preceding
outcomes, with 95 strict checks and 22 whole object pairs. Independent review
rereads every whole product and runtime stream. Four unchanged-copy controls
pass; one hundred altered-evidence controls reject. Seven patch or output
preflights reject before compiler or runtime calls.

The separate complete owner passes five of six 4,096-stage probes but still
times out on the Cupid-built Windows UNC caller. A 512-stage diagnosis reduces
constructor directory stats from 4,735 to 3,709 and directory resolutions from
2,066 to 1,040 while retaining all 515 original-request checks. Per-file opens,
metadata checks and both views remain intact. The old single-request counter
excludes the new groups.

The 99 producer inputs, fifteen installed seeds and three Python coordinators
retain their ownership. Normal ownership remains 449 CupidBuild actions across
452 transforms. This component keeps the accepted 77,802-byte manual and
9,307,048-byte raw kernel.

[The component record](NATIVE-FILE-REQUEST-GROUP.md) carries the held patch, portable receipts and preserved failures.

## Path observation group manual acceptance, 2026-10-11

The OS manual records retained path observation groups, provisional callback
kinds, permanent failure and borrower lifetime. Both complete host builds and
normal-root acceptance pass. Independent review compares all 429 whole objects,
four linked products, six user products and every byte of the 209,715,200-byte
image. All six strict SMP boots, sixteen exact artifact gates per build and
seventeen root artifact-policy methods pass.

The manual grows by 1,839 bytes to 77,802 bytes. The raw kernel grows by
1,840 bytes to 9,307,048 bytes. One byte of layout padding accounts for the difference between raw-kernel
and manual growth.
Three measured kernel policy rows change. Only the embedded manual object changes;
the other 428 objects retain their preceding bytes. The held path-group replay
keeps `cf52cd12` and its original manual and policy. Complete native input
ownership remains unqualified on Windows UNC paths. Normal ownership stays
at 449 CupidBuild actions and three Python coordinators.

The [acceptance record](PATH-OBSERVATION-GROUP-MANUAL.md) carries the measured sizes and complete paired and root receipts.

## Retained path observation groups, 2026-10-11

The held host API captures ordinary file, directory and first-absence observations
as one serialized group. Complete validation brackets capture, while every path
keeps root metadata, immediate-parent and fresh no-follow leaf checks. Callback
kinds remain provisional; failure clears results and poisons the observer.
Active capture rejects revalidation, closure, reentry and transaction borrowing.

Both complete repository replays pass 168 new cases and all 3,060 preceding API
outcomes, with 91 strict checks and 21 whole object pairs. Independent review
rereads every whole product and runtime result. Four unchanged-copy controls pass; sixty altered-evidence controls
reject. The complete owner still times out on both Windows UNC callers at
sixty seconds. Its separate query diagnosis preserves both views and payload
checks while identifying temporary selection and original-request validation
as the sources of repeated parent-directory resolution.

The 99 active producer inputs, fifteen installed seeds and three Python
coordinators retain their ownership. Normal ownership remains 449 CupidBuild
actions across 452 transforms. This component checkpoint keeps its accepted
75,963-byte manual and 9,305,208-byte raw kernel.

[The component record](NATIVE-PATH-OBSERVATION-GROUP.md) carries the held patch, complete receipts and constructor diagnosis.

## Retained file stream groups, 2026-10-11

The held host API supplies serialized capture of retained regular files, with
complete validation at both group boundaries and immediate parent, no-follow
leaf, metadata and digest checks for every member. Callback bytes remain
provisional; failed capture clears all results and poisons the observer. Active
capture rejects revalidation, closure, recursive capture and transaction borrowing.
An existing borrower cannot validate during capture. Original-request binding
reuses validated parent metadata without dropping fresh name or leaf checks.

Both complete replays pass 144 new cases and all 2,916 preceding outcomes.
All 87 strict checks pass; independent review rereads every whole product and
complete runtime result. The fresh complete input-owner probe still exceeds
sixty seconds on both Windows UNC callers. See
[the record](NATIVE-RETAINED-STREAM-GROUP.md). Normal source and seeds retain
their ownership.

The preceding [OS manual acceptance](RETAINED-STREAM-GROUP-MANUAL.md) passes
paired normal builds, complete product comparison and six strict SMP boots.
The manual is 75,963 bytes and the raw kernel is 9,305,208 bytes. Only the
raw-kernel exact policy row changes; producer source, seeds and the three
Python coordinators retain their accepted ownership.

## Shared source selection and bindings, 2026-10-10

Held host, source-file and image-stage APIs supply temporary original-request
selection, a validated first borrowed view, captured file/parent comparison
and fresh binding checks against retained regular files. Temporary observers
permanently reject publication borrowing. Complete retained roots and payload
checks remain required. Indexed lookup preserves stale older observations;
checked Windows paths use existing wide calls with their original normalized
name and UTF-8 limits.

Both complete repository replays pass 862 new API calls, every preceding
outcome and 83 strict checks. Independent whole-product and runtime review
passes, including twenty useful verifier rejection controls. Complete discovery and
distinct present-stage capacity remain unqualified on Windows, whose final
two 4,096-input UNC phase processes exceed sixty seconds. See
[the record](NATIVE-SOURCE-SELECTION.md). Normal source and seeds retain their
existing ownership.

## Hosted allocator, 2026-10-10

Shared runtime source has size-bin free-block search on both hosts and shared
Windows regions for small allocations. Checked Cupid-built contracts exercise
allocation density, sixteen-byte alignment, mixed-size mutation, coalescing,
overflow and recovery after OS allocation/release failures. Complete platform
runtime contracts use the same ordinary allocator object. Both complete
producer qualifications pass for committed `1d852023`. Installed seed adoption
awaits replacement-tool consumer acceptance. See
[the heap record](HOSTED-HEAP.md).

## Hosted wide pointer offsets, 2026-10-07

Compiler source accepts signed and unsigned eight-byte integer offsets for
complete-object pointer addition, subtraction, subscripts and compound
assignment. Its i386 address calculation retains target stride and single
operand evaluation. Floating offsets, incomplete and function referents, and
atomic access remain rejected. The Windows seek header and runtime agree on
the `LONG *` high-word argument. [The source record](WIDE-POINTER-OFFSETS.md)
distinguishes the compiler tests from native disk publication. Both complete
qualifications pass for `a1cc8f3a`; its exact pair is adopted after complete
paired OS, user, public-bootstrap and SDK checks. [The seed record](QUALIFIED-WIDE-POINTER-SEEDS.md) records
the release and all committed producer inputs.

## Qualified complete ISO and native ABI commands, 2026-10-06

Both complete `344a9eee` producer qualifications pass with the exact 92-input
snapshot and their retained behavior matrices. The installed `51f3c9ee` pair
passes 632 consumer selections, including sixteen declared platform skips.
Ten real ISO Make commands and ten native user Make commands pass across both
hosts. The complete ABI oracle report, six user product pairs, equal timestamps,
same-size declaration and opposite-cohort drift rejection, and recovery are
independently verified.

The native SDK author keeps all 74 stage comparisons with 101 publication
inputs. CUPMAN5/CUPMAN6 requests bind their captured seed context to the exact
supported plan; historical classic requests retain their own rules. Both hosts
pass the complete native and Cupid-built policy selection, plus release lifetime,
cache, output-validation and UTF-8 adapter regressions. All four default and long SDK
publications and both fresh OS/user builds, full object and artifact checks,
strict ls/SMP and feature 17 sessions pass independent paired verification.
All 74 stage-pair identities and 22 ELF artifacts match across the four SDK
runs. Independent installed checks pass on both hosts for the complete
fifteen-file cohort, committed source closures and complete native ABI. See
[ADR 0431](../adr/0431-carry-reviewed-releases-through-sdk-publication.md) and
[the handoff](NATIVE-ISO-HANDOFF.md).

## Toolchain publication from captured seed facts, 2026-10-04

The native publication policy accepts CUPMAN5 author and CUPMAN6 verification
requests with a captured Linux manifest identity, supported plan and six tool
identities. The adapters validate the cohort through the shared seed reader
and keep live observations through final checks. All publication inventories
and sixty-nine raw comparisons remain enforced. Classic CUPMAN4 and CUPMAN2
requests retain their historical seed checks. See
[ADR 0417](../adr/0417-pass-captured-seed-facts-to-toolchain-publication-policy.md).

Both complete f6a8b6dd producer qualifications and independent artifact checks
pass. Default and long-path new-parent consumption is running. Installation
and the native ABI Make handoff remain pending.

## Authorized Linux behavior plans, 2026-10-04

Release-qualified Linux fixtures now carry the captured candidate plan and its
digest. The previous fixture retained its parent's 27-source plan while the
ABI release required 29 sources, and the native reader correctly rejected it.
Authorization retains immutable plan bytes; a wrong digest fails before
publication. Actual prepared-tool replays and both host test selections pass.
Compiler inputs and tool bytes remain unchanged. Fresh committed complete
qualification and consumption remain required. See
[ADR 0416](../adr/0416-carry-authorized-linux-plans-into-behavior-fixtures.md).

## Artifact policy from captured seed facts, 2026-10-04

Source-head CupidBuild uses the shared release-aware seed readers before giving
captured sizes and digests to the artifact policy module. This admits the reviewed
82-input ABI profile and new release-supplied parents without adding parent hashes
to C source. The new CUPSIZE3 policy API preserves the complete size, owner,
observation and recovery rules. The original CUPSIZE2 API keeps its historical
manifest checks. See [the interface](ARTIFACT-OBSERVATIONS.md).

The source checkpoint passes both host test selections, a fresh Windows kernel
build, all sixteen artifact checks and a strict private four-CPU boot with a
completed `ls` command. The measured raw kernel is 9,586,032 bytes. Image
publication consumes that freshly built kernel; paired seed acceptance remains
separate.

Installed seeds and production ownership remain unchanged: 447 CupidBuild and
five Python actions across 452 transforms. Fresh committed producer proofs,
release consumption, installation and the ABI recipe handoff remain required.


## Native ABI bootstrap behavior gates, 2026-10-04

Both complete bootstrap matrices require `verify-user-abi --root ROOT` in
stage three and stage four. Each generation runs eleven positive and eleven
negative cases. The gate checks the complete independent oracle report,
Unicode paths and escaped literals, version and provider drift, four incomplete
literal forms, invalid UTF-8, missing input, argument rejection and recovery.

The retained behavior bundle includes the six declaration identities, the
oracle report, staged executable hashes and all case results. Each pair must
preserve the fixture tree, including bytes and timestamps. Original source
captures and executable bytes are rechecked around each pair. The declarations
remain separate from the 81-/82-input compiler producer snapshots.
See [ADR 0414](../adr/0414-qualify-native-abi-behavior-in-both-stage-matrices.md).

The Linux matrix now requires 73 success, 66 failure and seven help cases;
the native Windows matrix requires 60 success, 54 failure and seven help cases.
These are requirements enforced by the drivers and source audit. Fresh paired
release qualification is pending. Installed seeds and the normal Make ABI
recipe retain their current roles: 447 CupidBuild actions and five Python
actions across 452 transforms.

## Native syscall ABI command at toolchain head, 2026-10-03

Source-head CupidBuild provides `verify-user-abi --root ROOT`. It retains the
six ABI sources and their ancestors, validates the captured bytes, rechecks
those observations, and closes them before emitting the existing JSON report.
The standalone contract uses the same semantic module. Both enforce the
reviewed version-5 i386 ABI, including 103 fields, 412 table bytes, VFS layouts,
scalar and socket constants, and all 101 providers.

The memory API accepts bounded UTF-8 spans without trailing NUL bytes, shares
no mutable state, and clears the result on failure. The command creates no
files, locks or children. POSIX roots accept dot and repeated slash components;
parent components are rejected to preserve ancestor checks. Sequential source
rechecks do not imply an atomic snapshot. See
[ADR 0413](../adr/0413-share-syscall-abi-validation-with-cupidbuild.md).

Candidate plans now contain 29 C objects. The native seed reader and Python
import selector admit the new 80-, 81- and 82-input UTF-8 profiles with their
complete source, link and import identities. The Python installed-seed reader
remains pinned to the installed plan. Historical native profiles stay valid.
This is source-head work.
Installed seeds and the normal ABI recipe remain unchanged: 447 CupidBuild
actions and five Python actions across 452 transforms. Paired release
qualification and the recipe handoff remain open.

## Block static assertions at compiler head, 2026-10-03

The shared frontend accepts `_Static_assert` as a declaration in a function
compound. Local typedefs, object and parameter layout, enum shadowing, and
new enum definitions follow lexical scope. Successful assertions publish a
declaration record and no runtime expression. Existing IR validates its
binding slice and emits no assertion instructions. False assertions, malformed
messages, nonconstant expressions, invalid statement placement and configured
limits fail transactionally. This capability is not yet in the checked seeds
or private runtime compiler. See ADR 0412.
The shared IR passes strict GCC compilation after a local postfix validation
change. Floating update objects and signed-zero/NaN behavior are preserved.

## Checked user compiler handoff, 2026-10-01

Installed `78e71bd6` seeds carry the closed `compile-user` transaction.
Normal Make uses it for all three examples, preserving the freestanding profile,
configurable directories, object bytes and equal-output timestamps. Native and
CupidC-built callers, paired fixed points, self-consumers, the default Windows
profile and both complete publications pass. Paired final OS builds, platform
ABI checks and separate private four-CPU user boots pass.

User linking remains a separate Python transaction. Long Windows child working
directories and serial record atomicity remain unresolved. Full Doom gameplay,
audio quality, save/load, reboot and performance acceptance remain open.

See [the handoff](USER-COMPILE-HANDOFF.md) and [the paired proof](USER-COMPILE-PROOF.md).
Earlier sections retain their original checkpoint identities.

## Native user compilation source checkpoint, 2026-09-30

Source-head `compile-user` captures the three approved examples in two-record
bundles and retains configurable output parents through publication. Both host
callers reproduce the real objects; the shared staged gate and exact next-parent
reader checks pass. Committed native fixed points and final OS/user/boot replays
also pass on both hosts. Proposed-seed consumption, checked seed carriage and
Make adoption remain open. [The proof record](USER-COMPILE-PROOF.md) retains
the release-preview boundary.
[The source record](USER-COMPILE-SOURCE.md) retains evidence and recovery limits.

## Promoted long-file release, 2026-09-30

The installed `8403b0a8` pair passes native fixed points, long-profile
self-consumption on both hosts, and the complete default 76-input Windows
bootstrap. Independent checks bind the named committed closure and every
staged artifact. Both complete fresh OS builds produce identical 431-input
cohorts, sixteen artifacts and disk images with host compilers forbidden.
Both hosts also pass the settled-manual user, artifact and private four-CPU
disassembly/shell/SMP replay. The current 89-input publication passes native
Windows verification of its 77 producer inputs and 22 artifacts. Ownership
remains 441 CupidBuild actions and eleven Python actions. Native user
compilation, linking and full Doom runtime acceptance remain open.
See [the release record](LONG-FILE-RELEASE.md). Earlier sections retain their
original checkpoint identities.

## Production artifact handoff, 2026-09-29

Production artifact verification now runs directly through the promoted
CupidBuild command. Make passes both manifest selection options and waits for
ISO publication before the verifier observes the repository. The audited graph
has 441 CupidBuild actions and eleven Python actions across 452 transforms.
Python still coordinates three user compilations, three user links, two image
operations, two verification operations and hosted contract publication.

The corrected hosted inventory contains 412 active preprocessor cases. Fresh
publication verifies 22 artifacts and 67 stage pairs; all three hosted contracts
pass, including seven linked i386 executables. Independent paired OS verification
checks 1,534 captured sources, sixteen artifacts and 431 linker inputs per host.
Windows and Linux images and all three user programs match. Both private
four-CPU max/e1000 smokes pass disassembly, shell completion and SMP checks
without changing their source images. The kernel is 9,571,268 bytes; the image
SHA-256 is `ef8b033647fd7d68ca4dbb54c01f500ce3c9b4efaf12c488b24cbf8b78254a23`.

The retained reports are under
`build/bootstrap/native-artifact-handoff-os-v2/`: `paired-os-acceptance-v3.json`,
`linux-promoted-hosted-verification-v3.json`,
`independent-publication-files-v3.json`, `graph-verification-v3.json` and
`paired-policy-regressions-v1.json`. The graph suite covers 125 tests and policy
regressions cover 77 tests per host. Full Doom gameplay, audio, save/load, reboot
and performance acceptance remains outstanding.

## Earlier acceptance records

Native `verify-artifact-sizes` passes source integration acceptance. It checks
the paired release and sixteen artifacts through retained read-only observations.
The plans contain 76 producer inputs and 88 publication inputs. Staged proofs
match 41 Windows and 34 Linux outputs; full publication matches 67 stage pairs
and verifies 22 artifacts. Hosted acceptance and both private four-CPU
max/e1000 disassembly, shell and SMP smokes pass. Independent paired verification
checks 1,533 source inputs, sixteen artifacts and 431 link inputs per host;
images and all three user programs match. ADR 0408 records the boundary and limits.

The installed Linux and Windows seed pair comes from accepted source
`ec896462586597893dd197697ee3b68ce2c8e69b` and its 76-input snapshot. Both
promoted-seed self-bootstrap proofs reproduce all twelve installed tools,
with 41 Windows and 34 Linux stage-three/four artifacts matching. All 28
converged Windows Unicode-path commands pass. Promotion regressions cover
345 unique methods per host, with platform skips recorded separately; checked
callers pass 4,901 reader cases and 51 policy methods per host.

Full publication verifies 22 artifacts, 88 publication inputs and 67 stage
pairs. Hosted acceptance passes three commands and checks seven resulting
i386 executables. Independent paired OS acceptance rehashes 1,533 sources,
sixteen artifacts and 431 link inputs per host. Images and all three user
programs match; both private four-CPU max/e1000 disassembly, shell and SMP
smokes pass without changing their source images. The image SHA-256 is
`60743ecd68d29b13b7e63090f272f73cfffd14fe01772d273b10288a58b633d0`.

The promoted CupidBuild carries native `verify-artifact-sizes`. Production
still invokes the Python verifier, so ownership remains 440 CupidBuild and
twelve Python actions. Switching that Make edge and its dependency audit is
the next implementation step. ADR 0408 describes the native operation.

The installed UTF-8 seed pair from accepted commit `72170b06` passes promotion
acceptance. Its 73 producer inputs match the reviewed snapshot. Both hosts pass
425 native regression and API methods, 4,801 checked reader cases and 48 checked
artifact-policy tests. Platform skips remain recorded. Fresh staged proofs
match all 39 Windows and 32 Linux artifact pairs and reproduce the installed
tools; all 28 converged Windows Unicode-path commands pass.

Full publication passes with 22 artifacts and 65 stage pairs. Independent
paired OS verification checks 1,525 source files, sixteen artifacts and 431
link inputs per host. Images and all three user programs match. Both private
four-CPU max/e1000 smokes pass disassembly, shell completion and SMP checks,
without changing their source images. The accepted image SHA-256 is
`0faa80ca9d44fe8d32dda5c10fbfe8859e25ebb0543e547181b27af8187e7759`.

Promotion exposed a second parent-generation check in the artifact-size reader.
It now admits the exact conditional-assembly parent tuple and retains the two
preceding tuples. Tests reject unknown identities, mixed fields and complete
Windows parents from different generations. This reader is a publication input;
the 73 producer inputs remain unchanged. Ownership stays at 440 CupidBuild and
twelve Python participations.

## Pre-promotion acceptance

The preceding source acceptance used 73 tool producer inputs and 87 Toolchain
publication inputs, with the accepted 66-input seeds driving those builds.
The corrected graph audit includes all eight startup files. A checked-Cupid
preprocessor run passes 412 active source/profile cases, including the codec,
all three Windows adapter roles and the wide runtime configuration. Both
staged proofs pass independent byte verification, and all 28 converged
Unicode-path commands pass. The updated publication passes all 65 stage pairs
and its checked manifest verifier. Paired OS/runtime acceptance also passes
independent verification of 1,525 source inputs, sixteen artifacts and 431 link
inputs. Images and all three user programs match across hosts; both private
four-CPU smokes preserve their source images. Seed promotion remains separate.

The shared seed reader now accepts the exact `e4f2ed65` parent tuple alongside
its two existing generations. Linux binds the parent revision and manifest;
Windows binds both parent manifests and both revision fields as one tuple.
Mixed and unknown parents fail. Python selects the promoted Windows import
profile by its exact plan/count pair. The installed seeds remain unchanged
after the failed UTF-8 promotion was reverted. ADR 0407 records this boundary.

Source head exposes shared byte APIs for artifact-size policy, seed-image
validation, either host's seed manifest, and a paired twelve-image release
record. CupidBuild uses the shared manifest reader. The pair validator checks
both manifests against the release and hashes the supplied Linux manifest
bytes to verify the Windows plan binding. Release-file authority and retained
filesystem observations remain separate requirements.

The ADR 0400 integration used 66 bootstrap inputs and 80 Toolchain publication
inputs. Installed seeds then retained their verified 59-input generation. That
integration passed 46 API methods, 107 publication/manifest methods, 148 CLI
methods, and 4,694 checked byte cases per host. Both staged proofs pass:
32 Linux and 35 Windows artifact pairs match, with independently verified
source and artifact bytes. Paired OS/runtime acceptance passes under ADR 0400:
ABI validation, sixteen artifact checks, three user builds and private four-CPU
disassembly and shell smokes. Independent comparison confirms matching outputs
and images. The twelve remaining Python-coordinated operations have not moved.

Make invokes checked `cupidbuild compile-production` for the three generated
installation tables. CupidObj still generates their source. Each compilation
captures its source and five headers in a closed six-record `CUPSRC1` bundle:
`drivers/serial.h`, `kernel/core/types.h`, `kernel/fs/homefs.h`,
`kernel/fs/ramfs.h`, and `kernel/fs/vfs.h`. All five headers are Make
prerequisites for every table, including the two that previously omitted
`homefs.h`. The fixed kernel profile and 180-second compiler deadline remain
unchanged. Complete input checks precede reuse of an equal object, whose
timestamp is preserved. Failed transactions retain the previous output or
verified recovery evidence under the existing filesystem policy.

The 157 kernel-profile and 83 Doom recipes retain their checked native
coordinators. These 243 compiler roots already use `.cc`. The handoff changes
coordination without changing their language, arguments, or installed content.

Both checked six-tool cohorts come from source
`142a9737f618ab8500308576a1c222501d639e5f` and the same 59-input snapshot
`2346284239faf9f5571223587f2e2b2dfdd5197cffd41b97a12e234386810695`.
Clean proofs match all 29 Linux and 32 native Windows stage-three/stage-four
artifact pairs. Linux passes 46 failure, seven help, and 54 success groups;
Windows passes 34 failure, seven help, and 41 success groups. Each coordinator
uses its own generation's complete tool cohort. Independent promotion checks
bind the source inventory to the commit and verify stage membership and bytes,
executable formats, build plans, parent lineage, and the proposed seed pair.
The report checks reject ten altered Linux reports and thirteen Windows reports.

The promoted tools also carry the shared decoder initialization change from
ADR 0398. Candidate records are initialized after early rejection checks and
before decoded fields are written. Catalogue order, aliases, classifications,
and public-result initialization remain unchanged. CupidBuild carries the
in-memory user ELF validator, but the three user links still use their Python
transaction. Native path handling, input capture, inspection, and publication
remain required before that handoff.

The Linux manifest has SHA-256 `7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52`;
the Windows manifest has SHA-256 `2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd`.

The build-graph audit records 440 CupidBuild and 12 Python participations across
452 transforms. Python still coordinates three user compilations, three user
links, two image publications, three verification operations (artifact sizes,
user syscall ABI, and the Toolchain manifest), and one Toolchain build/manifest
publication. Make and host operating-system services remain required. GCC,
NASM, and host linkers are absent from the normal code-producing path.

User compilation must retain configurable `BUILD` directories, safe creation
of missing parents, and existing pathname support. A failed proof under a long
Windows checkout reproduced a pre-existing native compiler path limit with the
preceding checked seed: a 237-character output path succeeded and a
276-character path failed. The complete retry uses a shorter checkout without
changing source, tests, or deadlines. This workaround does not fix the compiler
limit; the user-compilation plan records the remaining work.

The bootstrap log records production replay, artifact-size checks, and
private SMP, disassembly, and `ls` smoke separately from the fixed-point proofs.

Fixed-point convergence, production replay, and runtime acceptance remain
separate checks. IWAD-backed Doom gameplay acceptance remains open.
`TempleOS/` remains read-only reference material and is excluded from builds
and progress counts.


Both earlier `16a86f5b` fixed-point proofs passed. The current checked seeds
carry the Windows full-cohort launch and POSIX working-directory repairs.
The earlier five-manual parallel replays passed on Windows and native Linux,
including all 16 artifact checks and image publication. Both produced the
same 9,550,844-byte raw kernel. The private four-CPU runtime frontiers on
the Linux image with E1000 and RTL8139 pass. A separate pinned-IWAD Doom
probe previously panicked during HomeFS rewriting. Later private probes did
not reproduce the panic but timed out before timedemo completion, including
a 1,200-second diagnostic that completed renderer initialization. Gameplay
acceptance remains open. The earlier `962e476b` Windows command-line
failure preserved the old raw kernel. The Windows image with preserved FAT
contents separately passes an SMP and `ls` smoke.

The matrix uses these statuses:

- **Observed**: the implementation is present in source and at least one relevant smoke was executed.
- **Partial**: useful implementation exists, but the required active-source or format coverage is not proven.
- **Missing**: no implementation satisfying the bootstrap contract was found.
- **Required**: the checked active-source audit proves the capability is exercised, but the Cupid implementation does not yet satisfy it.

Checked-tool launch repairs are **Observed** and carried by both seeds.
Windows retains one broad inspection of all 500 inputs without
exceeding the command-line limit. Anonymous POSIX author and capture paths use
the pinned `/proc` directory, while generic commands keep their requested cwd.
Tests cover exact full-cohort output, final-input rejection, seed drift after
timeout, and failed-launch child and descriptor cleanup. ADRs 0387 and 0389
record those boundaries. The earlier proofs passed 33/7/38 Linux and
21/7/25 Windows failure/help/success groups.

Publication recovery depends on retained-directory semantics. Native Linux
requires the prior output's exact identity, bytes, and timestamp after the
tested parent replacement. On DrvFS, a failed publication may instead retain
those same verified bytes in a backup while preserving foreign directory
identity, timestamp, and contents. Both paths retain ambiguous transaction
evidence. ADR 0388 distinguishes recovery from successful restoration.

Typed ISO pattern publication is **Production-owned**. Make selects
`cupidbuild assemble-iso-pattern` with the complete seed closure. CupidBuild
checks all 4,096 bytes, the exact data-only map, and checked CupidDis output,
then preserves or replaces the fixture under the shared transaction. The
recipe ignores standalone tool and Python overrides. Its audit rejects
changed arguments, missing or duplicate inputs, and profile scheduling edges.
Both repaired seeds carry the command, and ADR 0386 records the handoff.

At the earlier kernel-compiler handoff (ADR 0393), the recorded state was:

Typed Doom profile publication is **Production-owned**. Make calls the
promoted `generate-profile-manifest` transaction with its exact output,
profile inputs, Makefile, selected manifest, and six seed images. POSIX
parent preparation rejects existing links at either component before
`mkdir -p build/bootstrap`; Windows uses native parent preparation. The
transaction keeps CupidObj authorship, an independent native renderer,
unchanged timestamps, and guarded rollback. The graph records 354 CupidBuild
and 98 Python participations. ADR 0383 records the handoff.

The profile check runs before normal writers in its three scanned source
roots. Make gates all 254 matching outputs, including generated installation
sources, through 171 order-only dependencies and 83 existing Doom content
dependencies. Unrelated roots remain parallel;
directory-drift rejection stays strict. The audit records these edges as
`order_only_inputs`, separate from content inputs, while retaining the
existing user ABI gate in graph reachability.

The following seed evidence belongs to the preceding `9d2529a7` checkpoint.

Both seeds bind revision `9d2529a718672edcd970f24960535db6ddbde5e4`
and the 59-input snapshot
`bb4f598b2f72140d82d01fbfdedc14e4c774965d08c155ca848596daf3aa054f`.
Their clean candidate fixed points passed 36/7/42 failure/help/success groups
on Linux and 24/7/29 on native Windows. ADR 0393 records the promotion.

The repaired Windows publisher restores a rejected candidate through a verified
read/traverse directory handle before reacquiring cleanup authority. The
checked seed carries this rename-back repair without relaxing frozen-input
protection. ADR 0385 records the source contract.

Typed kernel flattening is **Production-owned**. CupidBuild accepts the
strict production input manifest, freezes up to 500 named inputs plus the
six-tool seed, and preserves ADR 0318's one-call broad CupidDis contract. It
rejects colons in every logical input path so Windows alternate data streams
cannot enter the frozen cohort. It
then applies linked local-target and code-anchor checks, runs CupidObj `flat`,
and compares those bytes with an independent `PT_LOAD` or allocated-section
renderer before guarded publication. A CupidC-built image
processed all 431 production inputs and reproduced the tracked 9,513,536-byte
kernel exactly. The paired Linux 28/6/35 and native Windows 17/6/22 matrices
define success and rollback cases and converged from revision
`0232cb57aad5d6bdfd7bd77499762514b2f0ebfd`. The normal Make recipe invokes the promoted transaction directly.
ADR 0372 records the source capability, ADR 0374 records its first carriage,
and ADR 0375 records the production handoff.

Hosted `strrchr` is **Carried by both active seeds**. The declaration and static
i386 implementation follow the standard last-match and terminating-null
semantics, and the Cupid-built runtime contract covers matches, misses, and
the null terminator.

Native checked CupidC, CupidObj, and CupidLD launch is **Observed in the
promoted seeds**. `cupidbuild run`
validates a promoted manifest, all six
tools, seed membership, declared bytes, and host execution profiles. Linux
creates no `.cupidbuild-run` namespace. It freezes every seed input in a fully
sealed anonymous memfd and pins the working directory by descriptor. The child
calls `fchdir` before remapping its streams. A retained tool descriptor in slot
0, 1, or 2 is duplicated above the standard descriptors before native
`fexecve` or static i386 `execveat`. The `dup2`, pipe read and write, and wait
loops retry `EINTR`; `dup2` also retries `EBUSY`. Captured streams are
anonymous memfds that become fully sealed before reading. A close-on-exec
launch-status pipe preserves an exact child exit of 125. The static i386
startup exports `cupid_linux_syscall5` for this descriptor path.

The promoted images admit CupidC, CupidObj, and CupidLD and reject CupidASM,
CupidDis, and CupidBuild.
Direct and checked CupidC paths produce the same i386 relocatable object, and
a syntax error forwards the compiler diagnostic and status without replacing
an existing output. Direct and checked CupidLD paths produce the same
fixed-address ELF. Both fixed-point drivers run a checked CupidObj success and
failure through consecutive CupidBuild generations. At the ADR 0360 runner
checkpoint, the matrices contained
25/6/32 failure, help, and success cases on Linux and 14/6/19 on native
Windows. ADR 0360 records that extension and behavior gate. The active pair carries the checked CupidC cases and typed JPEG,
kernel-symbol, kernel-flatten, profile, and ISO pattern transactions. Its candidate matrices
passed 33/7/38 on Linux and 21/7/25 on Windows. ADR 0376 records compiler
admission, and ADR 0382 records its seed carriage.

Windows pins and rechecks the working-directory identity. It uses a
handle-pinned private root and files, retains a tool handle without write or
delete sharing through `CreateProcessA`, and forwards captured streams in
binary mode to preserve exact bytes. `STARTUPINFOEXA` carries an exact inherited
handle list containing standard input, standard output, and standard error.
Borrowed stream handles are inheritable only around the single-threaded launch
window, and unrelated inheritable handles remain unavailable to the child.
Cleanup deletes a file that changed in place when its identity still matches,
but preserves a replacement with a different identity. Both paths recheck the
live seed before forwarding output.

The focused checks passed. The Windows CupidBuild CLI suite completed 66
tests in 65.934 seconds with three expected skips. The host-runner Python
module completed eight tests in 0.962 seconds with four POSIX skips, and the
dedicated Make contract passed. The six-test CupidASM source suite passed in
3.771 seconds. Strict Windows and freestanding i386 adapter compilation passed,
as did timeout-and-seed-drift precedence. The command is present in both
promoted seeds and owns the 186 direct CupidObj recipes plus both normal kernel
links in the normal build.

The source-head CupidC admission rerun completed 106 CupidBuild and host-runner
tests in 117.338 seconds with seven platform skips. It covered direct and
checked compiler help, invalid options, a byte-identical compile, diagnostic
and status forwarding, output preservation, the existing seed-drift checks,
and private-runner cleanup. The fixed-point carrier and generated audit now
lock the three added cases on both host paths. That source-admission step did not change a production compiler wrapper.
The later ADR 0382 promotion carries the runner in both seeds.

The earlier ADR 0374 top-level replay passed after the exact-size check rejected the
updated CTXT payload and its policy was updated. All 16 exact artifacts passed.
The checkpoint sizes were 9,536,524 bytes for `kernel/kernel.bin`, 9,765,196 bytes
for `kernel/kernel.elf`, and 9,634,124 bytes for
`kernel/kernel.elf.pass1`. Whole-image CupidDis inspection and disk-image
staging passed as part of the same replay. A preceding 9,501,220-byte
checkpoint, which differed only in embedded manual text, completed the strong
four-vCPU E1000 runtime contract and ran `/bin/ls.cc`. The final
documentation-bearing image passed the same private gate and reached normal
`/bin/ls.cc` JIT completion.

The complete 129-case bootstrap-seed module finished with 126 passes. Its two
fixed points built successfully, but three final assertions still described
the older seed transition and Windows producer suffix. After those expectations
were corrected, the focused privacy case passed in 0.700 seconds. Complete
reruns then passed the native Windows fixed point in 1,847.207 seconds and the
Linux fixed point in 2,158.113 seconds. The complete module then passed all 129
cases in 3,569.451 seconds. Production ownership is now observed for four
guarded assembly publications, the guarded JPEG publication, 186 direct
CupidObj recipes, and both normal kernel links. Kernel-symbol, kernel-flatten,
and profile publication also use typed CupidBuild transactions. The disk and
ISO paths keep their Python contracts.

Hosted `<stddef.h>` is **Observed at source head**. The static i386 include
profile supplies `ptrdiff_t`, `wchar_t`, `max_align_t`, and `offsetof`, while
`cupid_host_abi.h` remains the single definition point for the target's
unsigned 32-bit `size_t` and `NULL`. A checked-seed test compiles both the
public CupidBuild `size_t` API and the complete header contract to validated
i386 relocatable objects. Strict CupidC accepts the implementation
`__builtin_offsetof` operation and folds a valid member offset; an exact
negative rejects a missing member. GNU-only alignment spellings remain
separate.

The first Linux and native Windows candidates stopped on the missing header
before they could publish. The ADR 0374 pair froze 59 inputs; its
kernel-flatten-capable snapshot had
SHA-256
`0b591a0bef928186641b3aa1fb98c1e145e6c4905c8b6cb87c34a1ace4bc87d2`.
That earlier pair bound the 59-input closure. Source CupidBuild
accepts a promoted v2 `source_input_count` of exactly 58 or 59 and rejects 57
and 60, retaining a bounded path from the preceding generation. The first
59-input promotion attempt failed closed during the normal build with
`fixed-point provenance differs`; no invalid seed entered either checked
directory. The ADR 0374 Linux and native Windows candidates from revision
`0232cb57aad5d6bdfd7bd77499762514b2f0ebfd` converged, and both promoted
cohorts then consumed themselves with all six initial images equal to stage
two. The normal JPEG and kernel-symbol recipes now use promoted typed
transactions directly. Production ownership is **Observed**. ADR 0366 records
the compatibility boundary, ADR 0367 records the preceding pair, ADR 0368
records the JPEG handoff, ADR 0370 records the kernel-symbol pair, ADR 0371
records its handoff, and ADR 0374 records the preceding pair; ADR 0393 records the active pair.

CupidBuild guarded assembly publication is **Observed at source head**. It now
parses the frozen manifest and enforces exact JSON fields, the host schema and
target, fixed-point provenance, the six artifact records and producer roles,
and the full Linux build plan. It accepts whitespace and field-order changes
while rejecting malformed or trailing JSON, duplicate or unknown fields, and
contract drift before tool execution. Artifact bytes remain bound by size and
SHA-256 after they are frozen. It also requires the exact case-sensitive six
manifest names to be the complete case-insensitive `.elf` or `.exe` directory
membership. The command repeats that check after every attempted tool launch,
including a nonzero exit or timeout. All six frozen images must
match the static i386 ELF32 or strict CupidLD PE32 profile before execution.

Guarded calls now pass `--caller-owned-output` to CupidASM. The assembler
writes the object, raw image, and optional map into the identity retained by
CupidBuild and bypasses standalone `.cupid-as-*` recovery for that call.
Standalone CupidASM keeps its recoverable publisher. Raw output and map paths
must stay distinct by normalized spelling, existing file identity, and an
aliased existing parent plus matching leaf name. Windows also separates
read-shared frozen inputs from mutable candidates and reopens only the same
fully verified frozen identity for cleanup. ADR 0381 records both contracts.

The object gate requires known instruction coverage, local targets, and
defined function anchors at instruction starts. Public rollback tests cover
those failures as well as links, aliases, input drift, locks, cleanup, and
replacement recovery. The full suite passes on native Windows and Linux. The
check and object rename are separate operations, so lock ownership remains a
cooperative publisher protocol rather than protection from arbitrary path
mutation.

The typed raw-image boundary is **Observed in the promoted seeds**. Bootloader
publication requires an exact 2,560-byte candidate and a nonempty private v2
map. SMP-trampoline publication requires an exact 4,096-byte candidate and the
complete active mixed-mode map. CupidDis applies known-decode, local-target,
and source-edge checks before either image can replace its predecessor. The
refreshed Linux and Windows seeds carry both commands, and their
self-consumption proofs match all six stage-two images. Both normal raw recipes
now invoke the promoted CupidBuild seed directly with the complete production
seed closure. Forced Windows and Linux rebuilds reproduce the established
images with Python unavailable.

Six-tool fixed-point construction is **Observed with checked v2 seeds**. The
coordinator reads CupidBuild's three sources and link from the active plan.
Linux stages freeze 59 inputs
and build 22 C objects, one startup object, and six tools. Native Windows adds
its publication runtime and three startup objects. Both final-stage comparators
and both behavior gates include CupidBuild. Fresh proofs pass from common
source snapshot
`0b591a0bef928186641b3aa1fb98c1e145e6c4905c8b6cb87c34a1ace4bc87d2`.

Production ownership is **Partial**. The promoted CupidBuild seed directly owns
the normal ISR and context-switch objects plus the bootloader and SMP-trampoline
raw images, JPEG and kernel-symbol publication, and final raw-kernel
publication. Other normal recipes and both fixed-point coordinators retain
their existing Python entry points.

The source-head hosted self-link is **Observed** for CupidBuild. The exact link
contract receives a separate CupidBuild output and links it beside the other
five seed tools and the static runtime probe. That closure added standard binary
`memchr` to the hosted i386 `string.h` and runtime. The runtime behavior probe
covers matches, unsigned-byte conversion, embedded zero, absence, and an empty
range. The promoted fixed point now carries this link.

The final post-CTXT capability inventory is backed by `ACTIVE-SOURCE-AUDIT.md`
and `audits/active-build.json`: 748 active language inputs across root, user, and
hosted Toolchain build roots, 255 stable feature IDs, 452 output transforms,
and an explicit i386 ILP32/cdecl/ELF32 contract. The language split is 32
assembly files, 302 C headers, and 414 Cupid C files. No ordinary C
translation unit remains in a supported root. Lexical counts are discovery
evidence; semantic completion still requires focused compiler and assembler
tests. `make bootstrap-audit` and `make check-bootstrap-audit` both pass. The current active-source
fixed-point inventory records failure, help, and success counts of 28/6/35 for
Linux and 17/6/22 for Windows. The promoted seed reports carry those same
inventories. Both seeds carry all six tools. The
normal linked-kernel path selects the static code-anchor rule.

The public user Make entry point is explicit: `all` is the default on Windows
and Linux, while `native-user-tools` remains an optional oracle target. The
root Make database also omits the unused `FAT_OFFSET_BYTES` variable. Live
image recipes pass `FAT_START_LBA` to the hostbuild interface. These Make
contracts change no Cupid capability, ownership count, or output transform.

The `c_source_ownership` audit checks that each active `.cc` source has a
checked compile or Toolchain contract edge, or an approved CupidObj
source-delivery edge. The full graph also checks the inventory of
unreachable sources. Historical sources and hosted C fixtures use the
same suffix with separate audit roles. The fixture drivers select C
with `-x c`. [Source suffix decision](../adr/0513-use-cc-for-retained-c-sources.md)

The last published inventory counts 646 direct designated initializers across 19
files.

At the earlier kernel-compiler handoff (ADR 0393), the recorded state was:

The source-current graph records 250 CupidC participations across the supported
roots: 246 ordinary C-output transforms plus the native Windows ABI,
artifact-size, Toolchain manifest verification, and Toolchain manifest
authoring. The
normal image cohort contains 239 checked-in objects plus the generated
kernel-symbol object. All 240 normal sources use `.cc`. The 22-source i386
Linux fixed point also uses `.cc`, including five roots shared with the normal
image. Three generated installation tables and three example programs account
for six more ordinary transforms. Linux runs the checked seed for the user
programs. Windows runs the checked native execution seed for the output-bearing
compile and link. The same seed builds a temporary PE ABI contract that runs
directly. An optional native comparison requires all six outputs to match. The
wrappers validate i386 `ET_REL` before publication. Checked production kernel,
generated-install, and user CupidC calls plus checked user CupidLD links use
the same runner as root commands. Each wrapper passes its existing six-tool
capture. After the private command returns, the runner reloads and verifies the
complete live cohort. Drift detected by the post-run check blocks publication.
CupidObj participates in 192 transforms. Its total includes the three
installation-source generators, the kernel-symbol source generator, the
normal disk image, repository ISO fixture, and Doom profile manifest. Root
`all` has 443 transforms, all with a Cupid participant. The size verifier emits
no OS artifact; checked CupidC, CupidASM, and CupidLD build its private
contract. CupidBuild participates in 354 transforms: 157 guarded kernel
compilations, two guarded assembly-object
publications, three guarded raw-image publications, typed JPEG publication,
186 ordinary CupidObj recipes, both normal kernel links, kernel-symbol
generation, kernel flattening, and Doom profile publication. Host Python remains present in 98
transforms as the host-side safety,
parity, and publication layer.
CupidDis participates in seven root transforms: kernel-symbol text generation,
strict mixed-mode inspection for the SMP trampoline and bootloader, guarded
publication for the ISR and context-switch objects, the ISO spanning fixture,
and the composite
`kernel.bin` path. The latter runs the promoted typed CupidBuild transaction
against one frozen cohort, with all 431 code inputs represented.
Three additional CupidDis participations inspect the private `hello`, `ls`,
and `cat` ELFs before publication, bringing the three-root total to ten.
For the normal disk image, Python builds an
independent oracle, composes the image around the checked CupidObj template,
and publishes it with the staged FAT contents. For the ISO, Python freezes the
typed inventory, checks CupidObj's bytes against its own renderer, rejects
drift or competing publishers, and replaces the output atomically. ADR 0204
records the installation-table transfer, ADR 0224 records the kernel-symbol
transfer, ADR 0238 records the disk-image transfer, and ADR 0241 records the
ISO transfer. ADR 0244 records the profile-manifest transfer. The user and
Toolchain publishers create their output directories. The user compiler pins
each POSIX or Windows directory component during preparation and rejects a
link, junction, or changed resolved path before releasing those pins. No
Python-only transform remains. Four Cupid-built semantic contracts participate.
The artifact-size contract observes sixteen paths: four OS outputs, six
Linux seed images, and six Windows seed images.
The external-program ABI gate has `cupid_c_contract` and `host_python`
participants. ADR 0245 records the graph boundary, ADR 0246 records the shared
invocation boundary, and ADR 0264 records the ABI contract transfer.
Checked-seed CupidLD includes a deterministic fixed-layout i386 PE32 serializer
and canonical import-table construction. Checked-seed CupidASM and CupidC build
a small imported command that Windows runs with exact output and exit checks.
The paired v2 seeds carry the 27/6/34 Linux and 16/6/21 Windows gates. The PE command is not used by a
normal recipe, so the ownership totals above do not change. ADR 0247 records
the format boundary, ADR 0248 records imports and direct loader execution,
ADR 0258 records the preceding seed, and ADRs 0265, 0280, and 0292 record later
carriage. ADR 0312 records the preceding local-target seed, ADR 0318 records
the preceding linked-image seed, ADR 0323 records the preceding code-anchor
seed, ADR 0336 records the parent seed, ADR 0361 records the preceding
checked-runner promotion, and ADR 0367 records the preceding pair, and ADR 0370 records the preceding pair.
The ADR 0241 production-handoff build completed in 502.232 seconds and produced a
209,715,200-byte image with SHA-256
`3f8c84cea61e5e8bfc4e6a5fc09a030a4d6451d258a4ca2ea6486a923d1d08e3`.
Its private four-vCPU e1000 frontier passed the exact ISO listing, final pass,
and JIT markers in 496.479 seconds.
CupidASM participates in five production transforms. Four produce boot or
kernel objects. The fifth assembles the ISO spanning fixture from
`test_iso/big_pattern.asm`, with CupidBuild checking the candidate and
controlling publication. ADR 0227 records CupidASM authorship; ADR 0386
records the direct transaction handoff.
Checked CupidBuild provides `assemble-iso-pattern`. It checks every
byte, the exact base-zero data-only raw map, and the checked CupidDis result
inside the shared transaction, with timestamp-preserving reuse. The fixed-point
matrices include success and wrong-pattern rollback. Both repaired seeds
carry the operation, and Make selects it with the complete seed closure.
ADR 0384 records this capability, and ADR 0386 records the recipe handoff.
The external-program ABI check captures the exact bytes of its six
declaration inputs, compares the reviewed i386 contract, and rechecks every
input before success. The hello, ls, and cat guest checks each boot a private
copy of the staged image. ADR 0133 records both consistency boundaries.

The separate runtime contract and all fifteen Toolchain contracts use `.cc`.
Stage-three and stage-four CupidC compile them at the checked i386 ABI, and
CupidLD links each contract with its matching implementation objects, runtime,
and CupidASM startup. All seventeen newly compiled objects and sixteen
executables must match byte for byte before Linux or WSL runs the runtime
probe from the stage-four cohort. Publication accepts only a dedicated `cupidc-contracts` directory
inside the source tree. The target is validated before work and again before
promotion, and an existing destination must already verify as a complete
cohort. Arbitrary directories, source trees, files, and symbolic links remain
untouched. The initial snapshot, private source copy, and newly discovered
live inventory must match exactly. This catches membership changes and a
transient edit copied before the live file is restored. Each contract run
derives the cohort from its requested executable, requires a named manifest
artifact, and verifies every artifact hash, the current 76-input contract set,
the checked seed manifest, and the 59-file candidate source inventory. The
76 inputs include the small Windows probe, the native Windows tool runtime,
startup, CupidLD publication runtime and bridge, direct runtime contract,
`direct.h`, `windows.h`, hosted `stddef.h`, both PE32 reader headers, the CupidBuild declarations
and Windows startup, the user ABI contract and its six
declarations, the Toolchain
Makefile, both strict C11 contract sources, and the Python publisher and
independent ABI oracle.
One captured manifest byte sequence supplies its SHA-256 value, decoded JSON,
schema validation, and checked build plan, so replacement during validation
cannot combine facts from separate reads.
The staged kernel ELF contract carries the complete `as_elf`, CupidLD,
CupidASM, x86, and ELF32 implementation closure. A checked run found the old
plan's three missing objects only after the isolated object compile completed;
CupidLD failed safely before publication. A direct plan contract now locks the
correct closure.
Fourteen ordinary contract compiles retain the worker pool and a 900-second
budget. The pool drains before `cupidc-object` compiles alone with a
1,800-second budget. The runtime compile and parallel link pool keep their
360-second limits. Timeout diagnostics name the stage, source, and budget.
The v2 contract manifest binds `stage-three` and `stage-four` as the compared
fixed-point pair. A positive record and a wrong-pair negative guard that exact
provenance. A stale verifier rejected the first complete 4,480.3-second rebuild
after all earlier gates passed, and transactional publication exposed nothing.
The final supported gate passed in 4,589.9 seconds. It compared seventeen
objects and sixteen executables between stages three and four, ran and
published stage four, verified 21 artifacts from 65 inputs, passed the syscall
ABI, and matched all three native Windows user objects and executables to
checked-seed output. The warmed path passed in 12.2 seconds.
The test programs stay outside the active 22-source plan because they do
not contribute to a tool image.
The probe covers the contract cohort's `%lld`, `%llu`, `%016llx`, and `%.*s`
requirements as well as invalid length and format combinations.
ADR 0195 records the runtime probe rename, and ADR 0196 records the full
contract transfer.

The Linux behavior reconstruction exposed one Windows-profile mismatch after
the preliminary convergence proofs. Four native tool images matched the direct
Windows proof. CupidDis had the same 387,584-byte size but SHA-256
`ad6147cd426e204756ec8bf52ae85c64fff9ad39b0bc26e5744f3c421be1e9aa`
through reconstruction and
`07cff807224c425d686e32d54dc1ad541f57aaa624f7b736bba0f9ef5001ce6a`
through the native proof. The reconstruction had omitted `_WIN32=1` from
`cupiddis_main.cc`. The Windows profile now applies it to every driver main.
A compile-and-link parity test covers CupidDis, and the audit rejects a plan
without the definition.

Some long-form rows retain the open-gap list recorded when that capability
landed. The current ownership summary at the start of this file, the floating
summary below, and the focused rows take precedence. Active hosted roots use
`HOSTED_I386_LINUX` or `HOSTED_I386_KERNEL_BRIDGE` at the four-byte target
ABI. The retired `HOSTED_TOOLCHAIN_64` profile has no active roots.

A data-only object may omit `.text` when its remaining sections and symbols
are valid. The strict checked-in frontier must compile all 156 roots twice.
Poisoned-host Make runs cover every recipe, and each recipe pins its complete
recursive header closure. The latest completed two-pass frontier predates the
156th source. Its 155 roots passed twice against a 445-file snapshot with SHA-256
`99d03de14f544f6a76d21ed147e62018873f1e2e8dfa2f4459830b69314432c2`.
Both object sets were byte-identical; each totaled 3,749,796 bytes. That graph
passed the two-link symbol and memory checks, clean normal and
partitioned image builds, and strong four-vCPU runtime gates for both NICs.
Those gates cover the TrueType glyph path and an exact baseline JPEG decode.
The fixed asset-free frontier now runs the default Doom search, an explicit
missing-IWAD path, requires the shell-return marker, and then requires a fresh
CupidC-built `ls`. ADR 0232 records the recovery gate. IWAD-backed gameplay
remains open.
The private CupidC unary-sign check allows its deliberate type diagnostic
only once inside the completed `feature13_double.cc` command. Stale,
repeated, and out-of-context compiler errors fail. A host oracle extracts and
compiles the active scalar-negation emitter before interpreting its bytes over
binary32 and binary64 values, including signed zero and NaN payloads.
The private compiler also compares matching or mixed scalar floating values
with `UCOMISS` or `UCOMISD` and a normalized integer result. Its parity path
makes every unordered relation false except `!=`. A second host oracle checks
the exact emitter bytes and interprets ordered values, signed zero,
subnormals, infinities, quiet NaNs, and signaling NaNs. The four-vCPU
feature13 command supplies guest execution evidence.
Private callers and callees now share four-byte slots for represented scalar
and pointer values and eight-byte slots for `double`. Direct, indirect, and
method calls evaluate arguments from left to right, then place complete words
at increasing cdecl addresses in source order. Parameter offsets and caller
cleanup use the same widths. The feature13 guest requires ten calls through
one `double, double, double, int` helper. A represented object pointer can
also fill a fixed signed or unsigned word parameter without changing its
i386 bits. Narrow and floating destinations remain rejected, and the existing
represented pointer-category rule is unchanged. The unchanged
`/bin/ctxt.cc` parser call reaches this coercion boundary. That source is an
include fragment, and `/bin/notepad.cc` includes it and passes private AOT
compilation.
Private decimal `float` and `double` tokens use a fixed 1536-bit integer
workspace and one nearest-even rounding at the requested IEEE width. An `f`
suffix selects binary32 before rounding. The converter covers subnormals,
finite limits, infinity, and signed zero, while focused error recovery keeps a
rejected token's first public diagnostic. The feature13 guest checks seven
exact payloads.
The generated `kernel/cpu/ksyms_data.cc` wrapper compiles 130,506 logical bytes packed as
little-endian `unsigned int` words with two zero bytes of tail padding.
The Doom wrapper separately freezes exact three-source and 80-source
allowlists and all 304 `.h` and `.inc` inputs. Its input manifest detects
membership and byte drift without changing its timestamp on an unchanged
scan.

At the earlier kernel-compiler handoff (ADR 0393), the recorded state was:

CupidC participates in 250 transforms, CupidBuild participates in 354, and no
supported transform invokes a host C compiler. Host Python participates in 98
transforms, including the composite root publications, external-program ABI
check, Toolchain contract cohort, and two ISO fixture operations. The graph
has no recursive Make transform. Checked paths freeze the complete seed before
each command.
The shared runner checks the live cohort again after root tool, checked
production CupidC, and checked user CupidLD commands. Make applies
`$(sort ...)` to every wildcard-discovered output list before generators and
the linker consume it.

ISO fixture generation is repository-owned. The graph classifies
`test_iso/fixtures/big.bin` as `assemble_flat_binary` with CupidASM, CupidDis,
and CupidBuild participation. The typed transaction freezes the source and
seed, checks the exact 4,096-byte pattern and data-only map, and inspects the
candidate before guarded publication. It classifies
`test_iso/hello.iso` as `package_iso9660_image` and records the writer,
its imported bootstrap helper, Makefile, fixture manifest, fixture root,
nested directories, and regular files as its exact inputs. Make carries the
same seven portable paths as explicit prerequisites, with a checked equality
contract against the manifest. The deterministic writer emits both ECMA-119
path tables, identifier-sorted bounded directory records, a forward
`RRIP_1991A` continuation, fixed names and metadata, and contiguous file
extents. It rejects undeclared paths and a ninth directory level, then
rechecks the manifest, frozen tree, and output before atomic replacement.
External ISO authors are optional maintenance oracles, not dependencies.
Windows libarchive lists all long names from the settled image, which also
passes the complete four-vCPU e1000 frontier with the exact six-name ISO
directory marker.

The first Windows and Linux comparison matched 426 of 430 kernel artifacts.
The four differences came from one JPEG object and its linked descendants.
Host FFmpeg had converted the tracked progressive source differently on the
two systems. The repository carries the accepted sequential baseline
bytes. Hostbuild validates and copies exact SOF0 or SOF1 input, rejects
progressive, unsupported, or malformed frames, and passes the private snapshot
to checked CupidObj. The normal build no longer uses FFmpeg, `jpegtran`,
`djpeg`, or `cjpeg`. The Linux kernel build passed in 607.7 seconds, and the
Windows root build passed in 341.6 seconds. All 430 frozen kernel artifacts
match byte for byte.

The matching outputs are the 800,860-byte JPEG object with SHA-256
`74ab86d88302c90385bb0b858632b0d6c4ac983d6be28c976dd1a3a348204b3e`,
the 8,579,824-byte pass-one ELF with SHA-256
`2350b1a4f32c674d386ca50d4be4f6be8308082291f2852cfecfde4ba151b4df`,
the 8,690,416-byte final ELF with SHA-256
`80b23fbd198f4aa9ec030ac69526b2d612c49e6d6328cfa01af9a0ef6217d8bb`,
and the 8,490,228-byte raw kernel with SHA-256
`53770a93658e757d25f5aeab9d3e434d4a3be2a1dc3fbe4b19869e5bf9820a06`.
The fresh 209,715,200-byte normal image has SHA-256
`e815d2ef67f114a26181f0e2cbde85f892cdadd487f8d9cbee9715e720800b3e`.
A private `/bin/ls.cc` JIT boot from it passed in 49.8 seconds. Its 35,033-byte
log has SHA-256
`74951551108b76fa1e7def8e525dbc50f0a7c62f19d5b47a70e4d1cf9961f21f`.

The checked seed finalizes a C11 external definition when compatible file-scope
declarations mix inline and non-inline forms, or when an inline declaration
uses `extern` with effective external linkage. An earlier `static`
declaration keeps the function internal, and every external-linkage inline
declaration now requires a definition in the same translation unit. This
covers the exact declaration set in `kernel/audio/nuked_opl3.cc`. Its
deterministic 40,424-byte object now belongs to the production graph through a
closed checked-seed recipe.

The public frontend now publishes decimal `float` and `double` constants as
exact IEEE binary32 or binary64 bits. Bounded integer arithmetic performs
round-to-nearest, ties-to-even conversion without a host floating library.
Static-duration scalar and aggregate leaves carry the target-width bits for
decimal constants, parentheses, and unary signs. Direct conversion between
the two widths preserves signed zero and rounds once before object emission.
Positive zero uses zero-filled storage when the object is writable. Negative
zero remains initialized data.
The IR and SSE emitter cover represented integer-to-floating conversions,
floating-to-signed conversions, floating-to-unsigned conversions through
represented four-byte targets, an explicit non-atomic `double` to `unsigned long long` cast,
and mixed represented integer and floating arithmetic. Unsigned four-byte
input and output use exact splits across the sign boundary. Unsigned-wide output
uses exact 2^32 decomposition and two bounded unsigned-word truncations.
All six matching or mixed-width comparisons use `UCOMISS` or `UCOMISD`.
Parity handling gives the required ordered and unordered results.
Static-duration scalars, fixed arrays, and complete records may contain
non-atomic long-double leaves. Implicit initialization zeros the complete
object. An explicit leaf accepts a represented integer constant expression
or a bounded decimal `L` literal with parentheses and unary signs. The emitter
keeps the ten x87 value bytes exact, clears both padding bytes, and uses
`.bss`, `.data`, or `.rodata` according to the payload and qualifiers. Atomic
leaves fail recursively without following pointers. All six runtime
comparisons accept matching non-atomic long-double operands and mixed `float`
or `double` operands. The x87 path uses
`FUCOMIP ST0, ST1`, balances the register stack, and preserves C's signed-zero
and unordered behavior. Runtime `float`, `double`, and automatic `long double`
values serve unary `!`, short-circuit logic, conditional selection, structured
conditions, and conversion to `_Bool`. Both signed zeros are false; finite
nonzero values, subnormals, infinities, and NaNs are true. Static initializer
conversion covers every represented integer kind and an enum whose compatible
integer type has the represented target layout. Integer input is packed
exactly into the 64-bit x87 significand. For integer destinations other than
`_Bool`, long-double input is truncated toward zero before the signed or
unsigned range check, so `-0.5L` converts to unsigned zero. `_Bool` tests the
original floating value. Integer-valued zero retains `ZERO` metadata.
Static long-double truth, all six comparisons, short-circuit logic, and
conditional selection use a target-only decoder and leave no runtime IR.
Binary32 and binary64 values, including signed infinities and NaNs, widen to
canonical x87 payloads. Represented x87 values narrow with round-to-nearest,
ties-to-even packing and deterministic special encodings. Canonical x87 zero,
subnormal, normal, infinity, and NaN payloads pass every frozen boundary.
Bounded finite normal decimal `L` tokens produce exact x87 significands and
biased exponents. Runtime arithmetic, all six comparisons, and conditional
selection convert every represented value integer or enum to `long double`.
Only the selected conditional arm is converted. The four arithmetic compound
operators accept mixed integer and floating operands in either lvalue
direction, use the floating common type, convert back to the left type, and
evaluate the destination once. C99 hexadecimal `float`, `double`, and `long
double` constants use bounded target-only integer arithmetic. Decimal
long-double subnormals, decimal ratios beyond the bounds of the ratio parser,
other floating-to-wide conversions, and
atomic mixed compound assignment remain open.
Ordinary non-atomic `float` and
`double` updates now use the shared hosted path; atomic and `long double`
updates remain explicit gaps.
Matching or mixed-width floating conditional arms retain their established
x87 path. ADR 0296 records mixed arithmetic compound assignment.

The active graph now records 250 CupidC participations, and no ordinary C
translation unit uses a host compiler. Its production cohorts pass strict
syntax, focused compiler and subsystem, repeat-emission, clean-image, and
strong four-vCPU runtime gates.
The lexer transfer has a deterministic wrapper compile, and the strong gate
boots the image that contains it. The established
four-vCPU GUI contract starts every discovered CPU, reaches e1000 traffic,
runs in-OS CupidC at `0x01100000`, and passes all 62 crypto, ASN.1, and X.509
checks. The e1000 and RTL8139 contracts also cover audio, input
reattachment, and six EHCI storage lifetimes. The fixed-address external-program
gate loads, exits, releases its lease, and loads again at `0x01C00000`. The X.509
gate covers parser, hostname, chain state, and embedded-root lookup paths rather than full trust
validation. The build audit checks the evaluated wrapper command and hashes
its ownership controls. The frontier and normal wrapper share one ELF
validator, and WSL cleanup is limited to the frontier's dedicated
private-directory pattern. CupidDis reports the same 4,420 global text-symbol
lines from both kernel passes. ADR 0123 records the latest
production transfer, ADR 0124 records the first broad source-path boundary,
ADR 0129 records the lexer transfer, ADR 0135 records the Nuked OPL3 transfer,
ADR 0167 records the FPU and SMP transfer, and ADR 0176 records the libm
transfer.

The hosted IR and emitter now preserve typed null conversion from an
explicit, proved zero cast to unqualified `void *`, including the kernel's
`((void *)0)` macro and computed integer constant expressions. The frontend
records the proof, and whole-unit IR validation rejects missing, misplaced, or
runtime-pointer provenance.
External arrays with unspecified bounds may produce a file address and decay
when their element type is complete and non-atomic. The array remains
incomplete for every value or storage operation. Deterministic contracts pin
the undefined symbol, relocation, element scale, and member offset used by the
active CA bundle.

The checked seed represents GNU integer atomic load, store, exchange, fetch-add,
and fetch-or on complete one-, two-, and four-byte objects with constant
memory orders. Their AST and Linear IR records preserve the evaluated pointer,
object width, and order. The i386 emitter uses ordinary loads and release
stores, memory `XCHG` for exchange and sequentially consistent store,
`LOCK XADD` for fetch-add, and a `LOCK CMPXCHG` retry loop for fetch-or.
Exact decoder and byte contracts cover each instruction family. The fetch-or
oracle also injects a competing update and checks the retry, returned old
value, memory result, narrow signedness, EBX preservation, and single
evaluation. Malformed and unsupported forms fail transactionally.

The checked seed carries all five operations and emits i386 ELF32 objects for
unchanged `acpi.cc`, `mp_tables.cc`, and the active EHCI fetch-or path. The
normal build owns the two SMP sources through that seed. Their renamed paths
must pass the final four-vCPU proof. Pointer atomics, eight-byte
atomics, runtime orders, HLE flags, atomic variadic reads, and atomic
aggregates remain open. ADR 0101 records the first atomic boundary, ADR 0107
adds fetch-or, and ADR 0108 records its seed promotion.

USB runtime contracts define lifetime and ownership.
The serialized reconciler keeps failed work queued, limits each poll to one
attempt per item, rotates retries behind ready peers, and backs repeated
failures off from 10 milliseconds to 1 second. It reuses device addresses and
block slots after safe release. An address assigned before an ambiguous
failure remains quarantined until reset, disconnect, or stale-generation
cleanup. Hub interrupt callbacks only report changes; the core owns teardown,
reset, enumeration, acknowledgement, and the post-acknowledgement reread.
The core requires a proved reset before a companion handoff can release a
quarantined address. EHCI sends only unquarantined low-speed K-state directly
to its companion and resets J-state before deciding ownership.
EHCI and UHCI registrations carry controller-local generations and in-flight
state, and cancellation waits for the matching callback and DMA use to become
quiescent. UHCI interrupt acknowledgement excludes HCHalted, preserving the
schedule-stop proof across an SMP IRQ race. Block references reject
saturation, and a failed mass-storage unregister restores the attached online
state. Compiled fixtures and 45 USB tests cover those paths. The 123 GUI gate
unit tests cover the runtime expectations and rejected forms. Live
e1000 and RTL8139 runs pass UHCI input reattachment and six EHCI storage
lifetimes. ADR 0109 records this boundary.

The checked seed represents every GNU assembly statement in unchanged
`kernel/core/ports.h`. Scalar IN and OUT retain their 8-bit, 16-bit, or
32-bit accumulator type and 16-bit DX input. Word-string IN and OUT retain
modifiable EDI or ESI pointers and an ECX count. The emitter writes the final
pointer and count back, restores the callee-saved string register, and leaves
EBX untouched. INSW accepts exactly one `memory` clobber, while unsupported
or duplicate clobbers fail before object publication. The exact decoded
sequences are `EC`, `EE`, `66 ED`, `66 EF`, `ED`, `EF`, `FC F3 66 6D`, and
`FC F3 66 6F`. The frontend publishes eight assembly records with 18 operands.
IR publishes 51 instructions with maximum stack depths of two for scalar
helpers and three for string helpers. The deterministic ELF32 proof has 408
text bytes, 916 total bytes, nine symbols, no relocations, and text
fingerprint `008def58`. The checked-seed standalone sweep passes 161 of 164
active non-Doom headers. `scheduler.h`, `simd_intrin.h`, and the macro-driven
exact-decimal test fixture remain exact failures. The 14-source production
handoff uses this
addition. A `memory` clobber on another represented extended statement acts
as a byte-free compiler barrier; basic assembly still rejects clobbers. ADR
0105 records the language boundary, ADR 0106 records the checked-seed refresh,
and ADR 0110 records the production handoff.

Checked-seed CupidC also represents the exact volatile `fxsave (%0)`
statements in `kernel/core/process.cc`. Their independent `r` operands retain
a four-byte object or `void` pointer after array decay, and each statement
retains its `memory` clobber. Linear IR consumes one pointer value and
validates the same metadata in reachable and unreachable code. The i386
emitter loads EAX and emits `0F AE 00` through the shared x86 model without a
temporary frame slot. A deterministic two-function object has 40 text bytes,
three symbols, and no relocations. The complete process source compiles twice
under `KERNEL_I386` to the same validated 30,216-byte object. The checked seed
carries this capability, and the normal Make graph uses it through the checked
kernel wrapper. ADR 0119 records the language boundary, and ADR 0123 records
the production transfer.

`float` and `double` values reach hosted IR and deterministic i386 object
emission through objects, assignment, calls, variadics, returns, matching or
mixed arithmetic, and conditional values. Decimal constants become exact
IEEE bits through bounded integer arithmetic. Static-duration scalar and
aggregate leaves use an integer-only IEEE evaluator for unary signs, the four
arithmetic operations, comparisons, casts, scalar truth, short-circuit logic,
and conditional selection. It rounds each semantic operation at binary32 or
binary64 width, covers represented signed and unsigned integers through
64 bits, and emits exact data including signed zero. The SSE path converts
represented integers to floating values, floating values to supported
integer widths, mixed integer and floating arithmetic, and all six floating
comparisons. Matching widths use `UCOMISS` or `UCOMISD`; mixed widths compare
as `double`. Parity handling gives C's unordered result for quiet and
signaling NaNs. The existing x87 transport model and the SSE execution oracle
check rounding, boundary values, operand order, call alignment, and frame
state. Automatic non-atomic `long double` values use twelve-byte objects.
Bounded normal decimal `L` tokens round an exact ratio to a 64-bit explicit
significand and biased x87 exponent, which the emitter writes as three exact
words before an 80-bit load. The same values support floating-width
conversion, unary plus and minus, and all four arithmetic
operators. Direct and indirect fixed, variadic, and unprototyped arguments use
twelve cdecl bytes. Functions return through x87 `ST0`; callers store direct
or indirect results in twelve-byte snapshots; and `va_arg(long double)`
advances the cursor by twelve bytes. Static-duration scalars, fixed arrays,
and complete records may contain non-atomic long-double leaves. Implicit
initialization zeros the complete object. Explicit leaves accept represented
integer constant expressions or bounded decimal `L` literals with unary signs.
Exact payloads use `.bss`, `.data`, or `.rodata` as appropriate. All six
matching or mixed long-double comparisons lower through `FUCOMIP` and a
balanced x87 stack. Runtime truth and `_Bool` conversion cover `float`,
`double`, and automatic `long double`. Runtime casts, assignments, arguments,
and returns convert between `long double` and every signed or unsigned i386
integer width. Integer output restores the x87 control word after truncation.
Static initializer conversion covers the same widths, plain `char`, `_Bool`,
and an enum whose compatible integer type has the represented target layout.
It packs integer magnitudes directly into x87 metadata. For integer
destinations other than `_Bool`, it truncates long-double payloads toward zero
before checking the range. `_Bool` tests the original floating value, so
`-0.5L` becomes true for `_Bool` but zero for an unsigned integer. Static
truth, comparison, short-circuit logic, conditional selection, and finite
floating-width conversion use target-only evaluation and produce final
initializer records without runtime IR. Linear IR
requires an unwrapped primitive base to have a recognized standard integer
kind with Cupid's canonical target size, signedness, and alignment. It checks
wrapper and base representation and one payload bit for `_Bool`. An enum's
compatible integer kind must be recognized. The enum, its unwrapped base, and
its compatible type must agree on size, signedness, integer, object, and
completeness flags, as well as alignment. A `QUALIFIED` node copies referenced
alignment unless it introduces `_Atomic`. An atomic introduction at any layer
raises alignment to at least the target atomic alignment. An
`ALIGNED` node requires an explicit, nonzero power-of-two alignment and may
lower the referenced alignment. Canonical x87 zero, subnormal, normal,
infinity, and NaN payloads pass the frontend, IR, and object boundaries.
Binary32 and binary64 special values convert through deterministic infinity
and quiet-NaN encodings. Runtime arithmetic, all six comparisons, and
conditional selection convert every represented value integer or enum to
`long double`, `float`, or `double` when that is the floating common type.
Wide integer input to `float` or `double` uses x87 `FILD` and the unsigned 2^64
correction before the value is stored at its C width. C99 hexadecimal values
round directly to binary32, binary64, or x87 extended width. Decimal
long-double subnormals, long-double decimal ratios beyond the bounded parser,
atomic floating compound assignment, atomic
and long-double increment or decrement, SIMD, and over-aligned object emission
remain open. Source-head decimal binary32 and binary64 subnormal literals are
covered by ADR 0293. ADR 0296 records mixed arithmetic compound assignment.

Private typedef declarations accept several value or pointer aliases in one
declaration and preserve pointer depth per declarator. One-dimensional
fixed-array aliases keep their positive count and element identity through
automatic, global, block-static, structure, class, and persistent REPL
storage. Parameters decay to element pointers; `sizeof` keeps the complete
array size. Array fields retain their complete size and record-element identity
through direct and pointer member access. The shared lvalue walk continues
through an indexed record element from either a record object or an element of
a record array. Contracts execute these paths and require focused, recoverable
errors for capacity, malformed lists, unsized or multidimensional aliases,
pointers to array aliases, incomplete record elements, overflowing storage,
array returns, casts, and `new`. ADR 0220 records the private boundary.

Private four-byte unsigned values now retain their type through aliases,
objects, pointers, parameters, results, arrays, fields, enum symbols, unary
operators, calls, and usual arithmetic conversion. Relations, division,
remainder, and right shift select unsigned i386 behavior; `/=` and `>>=` use
the same rules. Conditional expressions compute the common represented integer
type from both arms, `sizeof` produces unsigned `size_t`, and scalar function
or method returns convert through the declared result lane. All 40 kernel
bindings declared with a `uint32_t`, `size_t`, or `swap_handle_t` result publish
that unsigned lane; narrow unsigned results keep integer promotion.
Conversion to `double` is exact across the full `uint32_t` range, and the
`float` path rounds from that exact value. Floating-to-unsigned conversion
remains explicitly unsupported. The Browser uses this lane for the complete
ECMAScript array-index and length range. ADR 0221 records the compiler and
active-source boundary.

In the broader rows below, an open reference to floating computation or
comparison means work beyond the runtime boundary in ADR 0137 or the static
boundary in ADR 0147.

Plain assignment to a represented non-atomic bit field now reaches deterministic i386 ELF32 output when the declared storage unit is four bytes and fits inside the record. The value-producing IR operation is exercised through pointer-derived and indexed record addresses. Partial stores retain neighboring bits and return a truncated, sign-correct field value. Full-width stores do not read the old unit. Character-sized, Boolean, atomic, compact packed, compound, and update forms remain outside this capability.

Eight-byte integer constants, results, object values, declared parameters, named call arguments, ellipsis arguments, unprototyped-call arguments, and variadic reads now reach hosted IR and deterministic i386 object emission. One abstract value names an emitter-owned eight-byte frame snapshot. File objects, block statics, fixed automatic objects, pointer dereferences, ordinary members, and indexed elements can be loaded, initialized, assigned, mutated, chained, discarded, and returned. A declared or undeclared wide argument occupies eight cdecl stack bytes, and the result boundary places the low word in EAX and the high word in EDX. A wide `va_arg` produces an instruction-owned snapshot and advances the cursor by eight. Addition, subtraction, multiplication, division, remainder, unary plus, unary minus, bitwise complement, shifts, AND, OR, XOR, comparisons, logical operators, conditional selection, structured scalar conditions, signed and unsigned switch dispatch, compound assignment, prefix and postfix update, explicit represented-to-wide casts, same-rank signed-to-unsigned conversion, GNU wide-enum promotion, and conversion to or from represented integer widths use the same snapshot model. The unchanged `cfront_integer_mask`, `get_cpu_freq`, `ctool_buffer_put_le64`, `ctool_buffer_patch_le64`, `pp_if_value_truth`, `pp_if_is_negative`, `pp_if_signed_less`, `pp_if_signed_magnitude`, and X25519 `fe_carry` shapes guard active requirements. CupidASM's number parser and unary expression branch guard wide arithmetic, while X25519's `fe_mul_u32` helper guards wide-by-narrow multiplication. Full-body source guards also pin the active signed and unsigned quotient/remainder logic in the frontend and the wide overflow division in CupidASM's number parser. Atomic values remain outside the corresponding undeclared-parameter and variadic-read boundaries. ADR 0077 promotes a source `float` to the existing `double` ABI path at those call boundaries.

Explicit casts to `void` evaluate represented integer, object pointer, function pointer, supported C record, floating scalar, and `void` operands without producing a value. A represented scalar or C record emits typed `DISCARD`; a `void` expression leaves the abstract stack at its incoming depth. C record, wide-integer, and `double` lvalues are first captured in instruction-owned snapshots, so discarding them does not weaken normal lvalue conversion. The unchanged `ctool_host_allocate` and `ctool_host_release` helpers guard the original active requirement. The aligned scalar object proof has one 52-byte function, three symbols, and one direct-call relocation at text offset 43. Production e1000, desktop, and TCP code now uses this path. Cupid classes, array values, atomic operands, and floating expressions that need unsupported computation still fail before discard.

Automatic initializer lists for complete fixed arrays and structures reach hosted IR and deterministic object emission. One `ZERO_OBJECT` applies the aggregate's implicit-zero rule, then source-ordered explicit leaves store through direct `MEMBER_ADDRESS` and `ELEMENT_ADDRESS` paths. Supported C record and eight-byte integer leaves use their snapshot copy paths. A narrow character-array string leaf uses `COPY_STRING` after the complete root has been zeroed, so bytes beyond the retained source stay zero. The i386 emitter preserves EDI, establishes a forward direction with `CLD`, and uses `REP STOSB` for zeroing plus `REP MOVSB` for copies. Active guards pin the unchanged `no_name` and type-node initializers plus the automatic hexadecimal array in `drivers/serial.cc`. Explicit bit fields, Cupid class values, volatile or atomic aggregate subobjects, and floating scalar expression leaves remain unsupported in this path.

Block-scope compound literals reach the same hosted IR and object path. One absolute expression identity names the persistent unnamed automatic object at each source site. Its initializer runs at every evaluation, and `COMPOUND_LITERAL_ADDRESS` leaves the object's address as the lvalue result. Aggregate lists build in a separate slot through `COMPOUND_LITERAL_STAGING_ADDRESS`, then `COPY_OBJECT` commits the complete value after every initializer read has finished. A narrow `STRING` root zeroes its persistent array and copies the retained bytes directly. The audit records 40 compound-literal occurrences across four active files. Contracts emit the unchanged `(ctool_string_t){literal, size}` call and `(char[]){"Cupid"}` deterministically. Static-duration compound literals, variable-length literal objects, and the named-aggregate backward-jump alias case remain open.

Complete structures and unions use one value handle in hosted IR. A load snapshots the object bytes. Stores, conditional expressions, fixed and variadic calls, and returns reuse that snapshot. The i386 caller copies arguments into four-byte-rounded stack slots and clears the added bytes. Record results use a hidden pointer at `[EBP+8]`. The callee returns it in EAX and pops it with `RET 4`. The layout may contain arrays, bit fields, wide integers and floating members. Alignment is limited to four bytes. Volatile or atomic subobjects and Cupid class values remain open. The existing socket and desktop objects already use the structure path. [Record calling convention](../adr/0526-pass-records-through-i386-variadics.md)

Four-byte scalar, eight-byte integer, `double`, and twelve-byte `long double`
variadic calls and callees now cross the shared frontend, Linear IR, and i386
emitter. A source `float` also crosses after its required promotion to
`double`. The caller applies lvalue conversion, array and function decay,
integer promotion, and floating default promotion as required. Each call
keeps its actual count and a source-ordered slice of every actual
post-conversion type for cdecl sizing, order, indirect callee placement,
sixteen-byte alignment, and cleanup. A shared validator rejects gaps,
overlaps, missing or trailing entries, invalid type indices, and call
metadata owned by another instruction. In GNU C mode, `__builtin_va_list` is
a target `char *` cursor. Explicit start, argument, copy, and end operations
let a definition traverse non-atomic four-byte `int`, `long`, enum, and
pointer slots, signed or unsigned eight-byte integer slots including
represented wide enums, `double` slots, and `long double` slots. Eight-byte
integer and `double` reads and twelve-byte `long double` reads use
instruction-owned snapshots. The execution proofs read successive wide
integer, `double`, and `long double` values through the original cursor and
the first value through a copied cursor. Nested callers keep inner and outer
calls aligned and return the expected complete value. The active audit
records 51 variadic declarations. Record reads copy the object bytes and
advance the cursor by the four-byte-rounded slot size. Atomic cursors and
reads remain open. `va_arg(float)` receives an invalid-C diagnostic because
an unnamed `float` arrives as `double`.

Empty identifier-list definitions and unprototyped calls now cross the same
hosted path. A definition written with `()` has zero parameters and keeps its
non-prototype function type. Every argument at an unprototyped call site
receives the default argument promotions. Linear IR retains the actual count
and post-conversion type slice for direct or indirect cdecl emission. The
represented ABI accepts four-byte integers and pointers, signed or unsigned
eight-byte integers, existing `double` and `long double` values, and source
`float` values promoted to `double` at this boundary. Nonempty identifier
lists and aggregate arguments without declared parameter types remain open.

`ctool_c_parse` publishes compatible structure and union values through plain assignment, function return, automatic expression initialization, fixed arguments, and matching-record conditional expressions. It represents C11 null pointer constants with destination-typed `CTOOL_C_CONVERSION_NULL_POINTER` nodes in runtime AST contexts. Block bindings and file object definitions own a job-owned semantic initializer forest. Automatic scalars and whole records use `EXPRESSION` roots. Static objects use `ZERO`, target-converted `INTEGER`, copied narrow-array `STRING`, string `ADDRESS`, an `ADDRESS` of a linked file object or function, or recursive `LIST` records. Explicit static null pointer constants use destination-typed `ZERO` records, including aggregate leaves. File definitions retain definition facts separately from the canonical binding, and tentative definitions receive zero roots during translation-unit finalization. A binding address names a linked file object or function and may carry a checked signed target-byte addend from pointer arithmetic or a subscript with a represented integer constant expression. List edges retain direct member or array selectors in source order, including C11 designators and following positional clauses. Omitted subobjects remain implicit zero without an edge. Unknown-bound arrays complete from the greatest selected element plus one without changing a shared typedef. The forest records source semantics only. The separate `ctool_c_emit_object` operation assigns static storage, emits bytes and symbols, and lowers represented addresses and addends to `R_386_32` relocations. A bounded iterative query still enforces the C11 modifiable-record rule across complete records, nested records, unions, and arrays.

The object operation now consumes static roots owned by file definitions and block bindings. Block-static declarations emit no runtime initializer instructions. Their `LOCAL_ADDRESS` identities map to local ELF symbols and `R_386_32` relocations instead of automatic frame slots. File objects retain first placement, block statics follow in absolute binding order, and functions come afterward.

The generated active-source audit records the current lexical totals and build
graph. All twelve hermetic hosted Toolchain implementation gates parse
completely. Each five-number tuple reports definitions, statements,
expressions, block bindings, and initializers: `ctool.cc`
65/1,012/5,981/133/33; `cupidasm.cc` 84/3,146/20,714/346/196;
`cupidc_emit.cc` 368/9,323/77,764/1,132/755; `cupidc_frontend.cc`
463/17,775/116,566/2,647/1,597; `cupidc_ir.cc`
270/7,624/70,606/1,004/369; `cupidc_pp.cc` 143/3,932/25,287/479/286;
`cupidc_type.cc` 31/737/5,487/85/43; `cupiddis.cc`
83/1,907/12,277/206/150; `cupidld.cc` 82/2,875/18,200/369/337;
`cupidobj.cc` 140/3,451/23,768/532/452; `elf32.cc`
37/1,219/9,457/143/70; and `x86.cc` 65/1,866/12,549/200/17,124.

The deterministic object frontier contains those twelve implementation files plus `kernel/lang/as_elf.cc`. Hosted CupidC copies nested union storage inside supported structures, loads scalar members from structure rvalues, accepts a direct four-byte integer literal zero as a function-pointer null, converts object pointers to and from signed or unsigned eight-byte integers, and retains parenthesized or explicitly pointer-cast static string and binding addresses. In the detailed rows below, broad references to unsupported union values mean a union used directly as a value; nested union bytes inside a structure are represented. Checked four-byte i386 Linux profiles cover every C source in the static tool closure. Repository startup and runtime code link complete CupidC-built CupidC, CupidASM, CupidDis, CupidLD, CupidObj, and CupidBuild commands. The active Linux v2 seed carries those six images and their exact plan into a clean staged build. A paired PE v2 execution seed runs the same six tools directly on Windows for output-bearing production work and binds the exact Linux plan manifest. CupidC owns all 240 normal C transforms: 157 strict or generated roots and 83 Doom roots, all named `.cc`. The supported graph has no ordinary C translation unit and no host-C transform. Both active v2 fixed points build through stage four and compare stages three and four over the 59-input closure. The earlier five-tool proof timings remain checkpoint history. Optimization, Host Python removal, IWAD-backed gameplay, and an approved output-quality gate remain open.

The checked Windows seed now supplies every stage-two producer. Its CupidC
carries the 64 KiB arena-block policy required by Windows allocation
granularity and compiles the complete current source closure. The Linux seed
still supplies the reviewed build plan and paired provenance, but no Linux
executable runs during native Windows reconstruction. Native stage two builds
stage three, native stage three builds stage four, and the final two
generations remain the equality boundary. ADR 0341 records the former bridge;
ADR 0359 records its removal.

Those four proof times describe preceding checked cohorts. ADR 0292 records
their promotion. The active six-tool v2 seeds pass 36/7/42 failure, help, and
success cases on Linux and 24/7/29 on Windows. Both promoted v2 seeds reject
unmatched executable relocations and carry raw, relocatable, linked-local-target,
and code-anchor checks. ADRs 0312, 0318, 0323, and 0336 record the preceding
promotions; ADR 0361 records the preceding checked-runner promotion, ADR 0367
records the preceding six-tool pair, and ADR 0370 records the preceding pair.

Hosted function-pointer compatibility uses checked job scratch and a memoized worklist. It ignores top-level parameter `const`, `volatile`, and `restrict`, retains `_Atomic` and referent qualification, and applies the existing old-style default-promotion rule. A 24-level repeated callback graph pins the nonrecursive relation and constrained-arena rollback. A represented function pointer may cast to another function-pointer type or to and from a represented 32-bit integer without changing the target bits. Casting a represented function pointer to `void` still uses the ordinary discard path. Object-pointer interchange and narrower or wider integer forms remain unsupported. A separate 28-byte object proves an absolute relocation to a defined static function.

Detailed rows that quote 116 sources or decompose the checked-in cohort as
40, 71, five, and 28 describe the earlier ownership milestones. ADR 0115 adds
the first 20 source-driven roots. ADR 0123 adds eight more roots and the
generated kernel-symbol translation. ADR 0124 renames the other 111
exclusively CupidC-owned roots, and ADR 0126 finishes the five shared
Toolchain roots. The complete `.cc` boundary above supersedes those
compositions. Its path-sensitive proof passes.

Object-pointer qualification compares qualifiers carried by wrappers and immediate referent nodes. It accepts the representation-preserving `char **` to `char *const *` conversion used by the unchanged CupidLD command and keeps it as a no-op Linear IR conversion. Qualifier removal, atomic mismatch, and the unsafe deeper `char **` to `const char **` conversion remain errors.

## CupidC

ADR 0202 supersedes any older row below that lists runtime floating truth,
controlling expressions, or conversion to `_Bool` as unsupported. The shared
frontend, Linear IR, and i386 emitter now own those operations for non-atomic
`float`, `double`, and automatic `long double` values.

ADR 0260 likewise supersedes older broad rows that list static long-double
arithmetic as open. Checked-seed CupidC folds `+`, `-`, `*`, and `/` into
exact x87 initializer data without runtime IR. ADR 0265 records its seed
carriage.

The checked seed and source head have 604 x86 forms, 249 canonical mnemonics,
64 registers, and fingerprint `55A8970F`. The catalogue includes signed x87
`FILD` and `FISTP` memory operands at 16, 32, and 64 bits and canonical
`SETP` and `SETNP` byte predicates. Four forms cover canonical
SHRD. The forward x87 row encodes `FSUB ST(1), ST(0)` as `DC E9`. This
supersedes older counts below. ADR 0203 records seed carriage for `FLDZ` and
the other three preceding forms, ADR 0208 records forward-subtraction
carriage, and ADR 0226 records SHRD. ADR 0228 records SHRD's first seed
carriage, ADR 0243 records an earlier seed, ADR 0252 records the x87 integer
forms, ADR 0258 records the preceding seed, ADR 0259 records the parity
predicates, and ADRs 0265, 0280, 0292, 0312, and 0318 record preceding seeds.
ADR 0323 records the preceding code-anchor promotion, ADR 0336 records the
parent promotion, ADR 0353 records the paired v2 contract, ADR 0367 records
a preceding pair, and ADR 0393 records the active pair.

An earlier promoted-seed user frontier passed in 3,291.317 seconds. Its
private rebuild published all 21 contract artifacts only after stage two and
stage three matched. The resulting ABI report uses schema
`cupid.user-syscall-abi.v1`, pins version 5, 103 fields, 412 table bytes, and
101 providers, and retains ABI SHA-256
`3e4d31320b2f56d19d37796ef679d1abbb228de9f36c9520d2dd5ec430c3c0bc`.
The repeated hello, ls, and cat frontier covers 23 inputs with SHA-256
`f63919f4b4307278c825ebedf99391e3ec110646042ee397dac3a7ba330435d3`.
A fresh build in a unique output directory passed in 10.492 seconds and
reproduced the same six object and executable hashes. Disposable staged-copy
runs returned 0 for hello in 54.546 seconds, ls in 52.637 seconds, and cat in
80.043 seconds. Cat used a 62-byte marker-shaped fixture and passed the
negative serial-event boundary. The source and evidence images retained
SHA-256
`326844ca58c1f864a6b9a2480dfaeb5ed71ec3df22cdb46da17a6bb356e7e726`.

The exact-decimal fixture, fingerprint-bound x86 catalogue corpus, Toolchain
manifest contract, CupidBuild, and PE32 reader bring the source graph to 748
active language inputs, including 302 headers, and the live Toolchain
publication closure to 76 inputs. These source-current totals supersede the
older broad rows below.
The 65-input gate remains dated historical evidence.
The Linux seed manifest carries the checked build plan. The Windows v2 manifest
binds the same revision and snapshot, records its native plan identity, and
names the exact Linux v2 plan manifest. The host coordinator verifies that
pairing before native reconstruction.

The active assembly ownership contract covers all 32 assembly sources. Every
one is CupidASM-owned, including five Toolchain fixed-point startup sources and
the five production image inputs. An ownerless source fails unless it has an
explicit `host_fixture` or `host_oracle` classification with a reason. No
active input uses an exception. ADR 0327 records the contract.

The historical ADR 0360 schema-v3 cohort contained 22 artifacts, 75 publication
inputs, and 58 bootstrap inputs. Its 29,271-byte manifest has SHA-256
`5fab9706abe6d938e9aa4a355ebbae293fee5404475d3d20d2591d6a9e464011`,
and its final verifier accepted all 22 artifacts.

The current schema binds 76 publication inputs, 59 bootstrap inputs, and 22
artifacts. The earlier 16a cohort passed native `CUPMAN2` verification in a
stable copy; its manifest has SHA-256
`ba5e531172f4861237238d403f8119f229c3e6d1267a483277efc3f19e615c92`.
That result predates the preprocessor-count and ABI-consumer repairs in
`b25a3374`. Fresh publication with those repairs and refreshed self-host object
expectations agrees on all 62 stage pairs and passes native `CUPMAN2`
verification on Linux and Windows. Its 29,619-byte manifest has SHA-256
`419d1e6f3b4a90b1cbfae04f5aa397c900449efe7d4197b7116f0cadb5070afd`.
All six published tools match the checked Linux seed exactly.
The full executable suite and user build pass.

| Capability | Status | Baseline evidence and gap |
| --- | --- | --- |
| Cupid-built Toolchain manifest verification and authoring | Observed/Partial | Verify mode consumes a pinned `CUPMAN2` request and uses the host-selected checked seed, including a native PE on Windows. Converged stage-four Linux CupidC, CupidASM, and CupidLD also remain the author producers. Linux runs their static ELF, while Windows runs a validated native PE built from the same source, the checked Windows startup and runtime, and exact imports. Its `CUPMAN4` request carries the existing publication facts plus raw stage-three and stage-four bytes for 62 fixed-point pairs: 17 contract objects, 16 contract executables, 22 bootstrap C objects, one startup object, and six tool images. The author requires regular, nonempty, byte-identical streams, hashes both sides, derives the 17 schema-v3 object records, checks executable pairs against their artifact facts, and derives the fixed-point summary from the exact pair inventories. No caller `all_equal` field follows the pair lanes. It rejects missing, extra, duplicate, wrong-kind, empty, mismatched, malformed, truncated, trailing, and inconsistent evidence. The contract publisher uses a private pending bootstrap, the Cupid author decides first, and Python then repeats all 62 comparisons. Public bootstrap calls always compare before publishing. Python retains descriptor-pinned regular-file capture, process launch, live drift checks, private staging, rollback, and atomic replacement. Both checked Python launchers resolve `tools` from this checkout before consulting installed packages. Schema `cupid.toolchain-contracts.v3` remains unchanged. A checked-stage-four Windows integration test builds and runs the PE author with WSL translation blocked during execution, then matches the Python oracle bytes. The historical ADR 0360 `CUPMAN4` publication wrote a 29,271-byte manifest with SHA-256 `5fab9706abe6d938e9aa4a355ebbae293fee5404475d3d20d2591d6a9e464011`. It recorded 75 publication inputs and 58 candidate source inputs, and its final `CUPMAN2` verifier accepted all 22 artifacts. Current 76/59 schema counts and the separate 16a and post-repair acceptance states are recorded above. ADR 0302 records verification, ADR 0304 records authoring, ADR 0307 records raw stage-pair evidence, ADR 0311 records checkout-local contract imports, ADR 0322 records native Windows author execution, and ADR 0345 records the six-tool candidate expansion. |
| Hosted exact decimal and hexadecimal floating literals | Observed/Partial | CupidC uses bounded target-only integer workspaces to form accepted decimal ratios and C99 hexadecimal significands, then rounds once at binary32, binary64, or x87 extended width. Exact frontend, Linear IR, and ELF32 object contracts cover halfway parity, normal and subnormal boundaries, maximum finite values, infinity, signed underflow zero, suffix selection, extreme exponents, deterministic object bytes, malformed frozen data, and same-job recovery. Function-body fixtures carry `float`, `double`, and `long double` values through frontend, IR, and decoded object output. A 95-character decimal token passes, while the next character receives a focused diagnostic. Fresh Linux and native Windows fixed points include this source, converge, and are carried by the active v2 seeds. Long-double decimal ratios beyond the bounded parser remain open. This row supersedes hexadecimal gap statements in the broader floating rows below. ADR 0293 records exact decimal binary32 and binary64 parsing, and ADR 0349 records the hexadecimal extension. |
| Cupid-built external syscall ABI contract | Observed/Partial | The checked program snapshots and rereads six kernel and public declarations, then verifies version 5, 103 fields, 412 table bytes, the public i386 scalar types and constants, both VFS record layouts, and all 101 providers. Its field and provider fingerprints match the independent Python oracle. On Linux, stage-three and stage-four CupidC compile it with the Toolchain cohort, CupidLD links it with the hosted runtime, and the fixed-point publisher requires identical objects and executables before publishing stage four. On Windows, the execution seed builds a private PE from a frozen 26-file closure. CupidC compiles four objects, CupidASM assembles startup, and CupidLD links the reviewed imports. The checked PE runs directly against the same frozen six-file snapshot as the oracle. The operation validates every object and the PE, rejects source or seed drift, and never reads or changes the Linux publication. Focused tests cover field, scalar, constant, layout, provider, reread, selector, malformed PE, wrong seed, drift, occupied publication, and oracle failures. Host Python still owns snapshots, launch, and comparison. ADR 0264 records semantic ownership, and ADR 0295 records the native Windows path. |
| Normal CupidC kernel cohort | Observed/Partial | CupidC owns 240 normal transforms: 239 checked-in roots plus generated `kernel/cpu/ksyms_data.cc`. All 240 sources use `.cc`; the checked-in count includes 156 strict roots and the 83-root Doom cohort. The five Toolchain roots shared with the 22-source fixed point keep C semantics through explicit `-x c` in native recipes. Symbol generation runs private copies of the pass-one kernel and CupidDis, validates every output row and the i386 address range, rejects an empty text-symbol set or live drift, and publishes atomically. The compiler wrapper verifies the platform production seed, emits with fixed kernel or Doom profiles, validates i386 `ET_REL`, and replaces each object only after success. Its strict kernel profiles freeze reviewed per-source closures. Its Doom profiles freeze exact source membership and all visible headers and includes, then reject live drift in either set. A valid data-only object may omit `.text`. The production FPU policy uses Cupid's ELF reader and x86 decoder to require a CR4 write before floating work, followed by one `FNINIT` and one 32-bit memory `LDMXCSR`; it rejects helper calls and malformed ordering. Poisoned-host checks cover every recipe and include `AS`. The latest complete two-pass strict frontier predates the 156th source. Its 155 roots pass twice against a 445-file snapshot with SHA-256 `99d03de14f544f6a76d21ed147e62018873f1e2e8dfa2f4459830b69314432c2`; both object sets are byte-identical and total 3,749,796 bytes each. The current 156-source production build passes. The broader two-pass frontier targets 156 sources and 312 checked compilations; its latest rerun exceeded 2,340 seconds without a compiler diagnostic and is not a complete frontier pass. The 83 Doom roots pass their checked-seed frontiers and normal production recipes. An earlier clean-image checkpoint was 209,715,200 bytes with SHA-256 `2d0363b58a8319cb858c14e040c53334702dd72dc9856849764e4e0192a3ae29`; its 8,482,788-byte kernel had SHA-256 `28e8630956a79803dd4ee29e67fdbc049fbb848b188daa16f1a0b328b9525ed4`, matched the bytes at LBA 5, and left 3,907 sectors before FAT16. That checkpoint remains historical. Strong four-vCPU runtime gates cover both NICs, all three FPU milestones, the promoted SMP paths, the 29-check libm guest probe, the TrueType glyph path, every pixel from a byte-fixed baseline JPEG, the relocated stack, the expanded boot reservation, and Doom's asset-free startup and recovery paths. Host Python orchestration, optimization, complete fixed-point convergence, and IWAD-backed Doom behavior stay open. ADRs 0124 and 0126 record the naming transfer, ADR 0184 records Doom, ADR 0272 records native Windows production selection, ADR 0276 adds CupidLD to the checked kernel cohort, and ADR 0279 records the convergence rule. |
| C11 external inline definitions | Observed/Partial | CupidC finalizes compatible file-scope declaration sets after parsing the whole translation unit. A non-inline declaration paired with an inline definition, either order, and `extern inline` with effective external linkage provide an external definition. The canonical binding records that result while the definition keeps its exact spelling. Prior `static` linkage stays internal, and an external-linkage inline declaration without a definition fails at finalization. Pure external inline remains unsupported during lowering. Contracts cover the successful forms, reject the missing-definition constraint, malformed metadata, and conflicting or duplicate definitions, and prove same-job recovery. `kernel/audio/nuked_opl3.cc` compiles twice to the same validated 40,424-byte object, and CupidDis finds a defined global `OPL3_Generate4Ch` with only `memset` undefined. The checked seed carries the rule, and the closed production recipe, frontier, image, and runtime gates pass. ADR 0131 records the language boundary, ADR 0134 records the seed promotion, and ADR 0135 records the production transfer. |
| Generated installation tables | Observed | Checked-seed CupidObj owns the ramfs program table, homefs document table, and CupidASM demo table through its self-hosted `install-source` operation. The three normal Make recipes pass their ordinal inventories to the bin, docs, or demos mode and depend on `$(CUPIDOBJ_INPUTS)`. The checked request validates category spelling, duplicate paths, mixed categories, a 512-path ceiling, complete wrapped-symbol uniqueness, and output rollback. It preserves one exact BMP alias across the docs and home lists. The Python oracle applies the same rules before publication. Production output remains byte-identical to the pre-transfer files and Python oracle: bin is 46,335 bytes with SHA-256 `c79edeeaf909d6c204690acd31dd56ca91be4f65ed148fa8e5e9768ac8dc1d8f`, docs is 9,794 bytes with SHA-256 `cff3fc8943d4b1999869653b14a882d21a463471452e429b2d742d47107b13fc`, and demos is 12,845 bytes with SHA-256 `0d1f7ee032b13abbbe1767d75fe32c6f1ffa8b7014db44ae35c9d4c47ebb8305`. `tools/hostbuild.py` remains the parity oracle but is no longer a prerequisite or recipe owner for the three outputs. The audit records `generate_install_source` with `cupid_object` and `host_python`, while checked CupidC compiles all three `.cc` files under the fixed kernel profile. ADRs 0201, 0203, and 0204 record the operation, first seed carriage, and production transfer. ADRs 0205 and 0206 record the checked request corrections. |
| External ELF example programs | Observed/Partial | `hello.cc`, `ls.cc`, and `cat.cc` compile with CupidC and link with CupidLD. Before atomic publication, checked CupidDis requires known instructions, valid local targets, and valid static code anchors in each private ELF. A tool failure or output on either stream preserves the earlier executable. Linux runs the checked bootstrap seed directly. Windows builds and runs the ABI contract with checked native CupidC, CupidASM, and CupidLD, then uses the checked native cohort for compilation, link, and inspection. The ABI operation captures the public header and five kernel declarations, pins version 5, 103 ordered fields, a 412-byte i386 table, 101 providers, shared types and constants, and both VFS record layouts. Closed wrappers bind the user profile, `_start`, the `0x01C00000` base, and the two-MiB arena. The 23-input frontier repeats all six compile and link artifacts. Poisoned-path coverage rules out GCC, Clang, `ld`, and `cc`. Private-image boots execute hello, ls, and cat at the relocated base. Deliberate default image staging remains open. ADR 0326 records the inspection gate. |
| Floating scalar values and i386 cdecl ABI | Observed/Partial | The hosted frontend, IR, and object emitter move `float` and `double` values through objects, initialization, assignment, discard, calls, parameters, results, returns, ellipsis, and unprototyped calls. They support width conversion, matching or mixed arithmetic, conditional values, compound arithmetic assignment, prefix and postfix update, default argument promotion, `va_arg(double)`, and all six comparisons. Decimal constants keep exact target IEEE bits. Static-duration leaves use integer-only binary32 and binary64 arithmetic for unary signs, addition, subtraction, multiplication, division, comparisons, casts, scalar truth, short-circuit logic, conditional selection, and represented signed or unsigned integer conversion through 64 bits. The evaluator rounds to nearest with ties to even after each operation and preserves signed zero. Runtime casts and assignment conversion accept every represented signed or unsigned integer through 64 bits as input to `float` or `double`. Runtime `+`, `-`, `*`, `/`, all six comparisons, conditional selection, and the four arithmetic compound operators apply the same usual arithmetic conversions. Compound assignment accepts an integer and a floating operand in either lvalue direction, converts back to the declared left type, and evaluates the destination once. Inputs through four bytes use SSE, while wide inputs use x87 `FILD` with the unsigned 2^64 correction when required. Comparisons use `UCOMISS` or `UCOMISD`, widen a mixed pair to `double`, normalize the signed `int` result, and handle unordered inputs so only `!=` is true for NaN. The 74-function conversion object contains 13,549 text bytes with fingerprint `4FC4077B`, 75 symbols, and 135 relocations. Thirty-three execution cases cover signed and unsigned endpoints, precision boundaries, arithmetic, every predicate, both conditional directions, every mixed compound operator in both lvalue directions, assignment-result values, and one-time destination evaluation. Contracts also cover exact bits, signed and unsigned conversion boundaries, ordered values, signed zero, subnormals, infinities, quiet and signaling NaNs, useful rejection, determinism, call alignment, and frame state. The normal build exercises static floating data in `kernel/gfx/jpeg.cc` and the comparison path in `kernel/gfx/glyph_raster.cc`; their checked objects and guest paths pass. The checked seed also emits unchanged `kernel/doom/src/am_map.cc`. Automatic non-atomic `long double` values use twelve-byte objects and x87 80-bit transport for bounded finite normal decimal `L` tokens, floating-width conversion, unary plus and minus, addition, subtraction, multiplication, division, direct and indirect fixed, variadic, and unprototyped arguments, function returns, direct and indirect call results, and `va_arg(long double)`. The literal path rounds an exact ratio to a 64-bit explicit significand and biased exponent, then writes three deterministic words before an 80-bit load. Matching long-double operands and mixed `float` or `double` inputs support all six comparisons through a balanced `FUCOMIP` sequence. Signed zeros compare equal, and only `!=` is true for an unordered input. Non-atomic file-scope and block-static objects may be scalars, fixed arrays, or complete records with `long double` leaves. Implicit initialization zeros the complete object. An explicit leaf accepts a represented integer constant expression or a bounded decimal `L` literal with parentheses and unary signs. The emitter writes ten exact value bytes, clears both padding bytes, and selects `.bss`, `.data`, or `.rodata` from the payload and qualifiers. Runtime truth covers unary `!`, `&&`, `||`, the controlling operand of `?:`, the conditions of `if`, `while`, `do`, and `for`, and conversion to `_Bool` at all three represented widths. Runtime casts, assignments, arguments, and returns convert between `long double` and every signed or unsigned i386 integer width. Runtime arithmetic, all six comparisons, and conditional selection apply the usual arithmetic conversion from every represented value integer or enum to `long double`; only the selected conditional arm is converted. Static initializer conversion covers the same integer set, including `_Bool`, plain `char`, and an enum whose compatible integer type has the represented target layout. It preserves integer-valued `ZERO` records. For destinations other than `_Bool`, it truncates a long-double source toward zero before checking its range; `_Bool` tests the original floating value. Canonical x87 zero, subnormal, normal, infinity, and NaN payloads pass the frontend, Linear IR, and object boundaries. Checked-seed CupidC static long-double `+`, `-`, `*`, and `/` use target-only integer arithmetic, round to nearest with ties to even, preserve gradual underflow, and emit exact initializer data without runtime IR. Binary32 and binary64 infinities keep their sign when widened, and every NaN uses the canonical quiet payload. Decimal long-double subnormals and long-double decimal ratios beyond the bounded parser, other floating-to-wide conversions, SIMD, atomic floating compound assignment, atomic and long-double increment or decrement, and over-aligned emission remain open. ADRs 0076, 0077, 0079, 0091, 0125, 0136, 0137, 0139, 0147, 0196, 0199, 0202, 0229, 0250, 0251, 0253, 0254, 0255, 0256, 0260, 0263, 0287, 0288, 0289, 0293, and 0296 record the language boundaries. ADR 0265 records checked-seed carriage. |
| Double to unsigned-wide runtime conversion | Observed/Partial | Checked-seed CupidC accepts an explicit non-atomic `double` to `unsigned long long` cast. Linear IR retains one typed conversion. The i386 emitter divides by 2^32 for the high word, reconstructs that multiple exactly, subtracts it, and truncates the remainder for the low word. Each unsigned-word conversion splits at 2^31 before `CVTTSD2SI`. The decoder-driven execution oracle covers zero, positive and negative fractions, both sides of 2^32, 2^53 minus one, 2^63, the active `1.8e19` limit, and the largest binary64 value below 2^64. Frontend and IR negatives reject `float`, signed-wide, enum, atomic, implicit, and forged forms with rollback and recovery. Unchanged `kernel/core/string.cc` compiles twice to the same 14,460-byte ELF32 object with SHA-256 `d48bb6ea18b7124fbefeaca0d5d5ee8a517db950f21ea88e30ededd6c5c2a577`. The production recipe freezes `string.cc`, `string.h`, and `types.h`, validates the ELF32 object, and publishes it without a host compiler. ADR 0170 records the boundary, ADR 0174 records seed carriage, and ADR 0181 records production ownership. |
| In-OS JIT compilation and execution | Observed | Explicit `/bin/ls.cc` GUI smoke passed. The private compiler accepts runtime unary plus and minus for `char`, `int`, `float`, and `double`. Integers use EAX and `NEG`; floating values stay in XMM0 and negate by toggling only their IEEE-754 sign bit. `/bin/feature13_double.cc` proves negative binary32 and binary64 values, the exact binary32 negative-zero payload, unary plus, a useful string-operand diagnostic, recovery, and clean JIT completion. The fixed frontier requires `[feature13-unary] PASS float=-15 double=-9 zero=0x80000000 plus=9 reject=1 recovery=1` and rejects both feature failure markers. The private compiler also tags loop and switch frames. Switch-local `break` and `continue` through one or more switches remove saved selectors before jumping. Its small recursive dispatcher accepts 128 active controls and 1,024 active statement calls, rejects the next entry with a specific diagnostic, and restores both counters after a failed REPL evaluation. `/bin/feature25.cc` covers all three loop targets, nested switches, a nearest-inner-loop case, 600,000-iteration cleanup paths for both jump kinds, both accepted boundaries, both overflow failures, and recovery. It preserves `[feature25] PASS do=1 for=1 while=1 stack=1 reject=1 nearest=1` and adds `[feature25-depth] PASS control=1 overflow=1 recovery=1 statement=1 statement-overflow=1 statement-recovery=1`. ADR 0189 records the unary-sign boundary. |
| Private unsigned-word conversion and remainder assignment | Observed | The private JIT, AOT, and persistent REPL compiler converts scalar `float` and `double` values in C's defined interval to a four-byte unsigned word. Casts, global, block-static, and automatic initialization, plain direct or indirect assignment, array and record fields, fixed arguments, and returns share one split at 2^31. The lower half uses signed truncation directly; the upper half subtracts the exact threshold and restores bit 31. Values outside `(-1, 2^32)` have no promised result. The lexer and parser also support `%=` for signed and unsigned integer locals, globals, pointer targets, arrays, and direct or pointer record fields. Signed remainder uses `CDQ` and `IDIV`; unsigned remainder clears EDX and uses `DIV`. Every destination is evaluated once. Exact emitter, runtime, diagnostic, and recovery contracts pass as part of the 149-test private suite. The feature-13 boot gate requires `[feature13-unsigned] PASS conversions=4 remainders=2 once=1` and rejects distinct conversion or remainder failures. This changes private language behavior without moving a build owner. ADR 0249 records the boundary. |
| Private in-OS scalar floating truth | Observed | The private JIT and AOT compiler materializes C truth in EAX for runtime `float` and `double` values used by unary `!`, `if`, `?:`, `while`, `for`, and `do ... while`. It treats positive and negative zero as false and every finite nonzero value, infinity, and NaN as true. One lowering helper serves all six parser sites. Void expressions, structures by value, and SIMD vectors fail with `truth test requires a scalar operand`. A compiled exact-byte oracle covers binary32 and binary64 zero, subnormal, finite, infinite, quiet-NaN, and signaling-NaN payloads. `/bin/feature13_double.cc` requires `[feature13-truth] PASS zero=2 nonzero=3 control=255 nan=1` before clean JIT completion. This changes private compiler behavior but not build ownership. ADR 0193 records the boundary. |
| Browser JavaScript primitive numbers | Observed/Partial | The source-backed Browser stores numeric tokens in a `double` lane and copies that value into numeric AST nodes. Decimal, hexadecimal, binary, and octal literals are supported, with numeric separators only between valid digits. The lexer reports empty radix bodies, invalid binary or octal digits, misplaced separators, and identifier suffixes. Decimal exponents require a digit and cap evaluation at 400 steps. Primitive string conversion decodes UTF-8 while trimming the ECMAScript whitespace set, consumes the complete string, accepts decimal exponents, unsigned radix forms, and signed `Infinity`, and returns NaN for invalid input or `undefined`. Same-type primitive equality, null with undefined, Boolean-to-number equality, and number/string equality are represented. String relations compare UTF-16 code units. Unary minus preserves negative zero. Remainder and `%=` use `fmod`, while `+` and `+=` concatenate into the remaining 64 KiB string pool when either operand is a string. Pool exhaustion is an error instead of a truncated result. NaN and signed infinity have explicit output text. Finite formatting avoids out-of-range signed integer casts, uses plain notation below `1e21`, and switches to scientific notation for nonzero magnitudes below `1e-6` or at least `1e21`; it still keeps at most six fractional places rather than producing the shortest round-trip string. The asset-free `browser --selftest` reports 26 computed fields after ten expected diagnostics and a valid recovery script. Its conversion, relation, and string fields include Unicode whitespace, a supplementary-plane ordering case, exact 600-byte `+` and `+=` results, pool exhaustion, 4,294,967,295, `1e20`, and `1e-7`. Object-to-primitive conversion, signed radix strings, BigInt and legacy octal literals, shortest decimal formatting, and full ECMAScript coercion remain open. ADR 0210 records the first binary64 boundary; ADR 0218 records the expanded primitive lane. |
| Browser JavaScript assignment, scope, and bounded storage | Observed/Partial | Plain and compound assignment resolve an identifier, member receiver, or computed key before the right side runs. Compound operations load and store through the same saved reference, so receiver replacement and key side effects cannot redirect the write. The internal store copy is consumed instead of leaking one value-stack slot. A previously unresolved name is looked up again after its right side. Every binding records its scope owner; declarations search only that scope, while expression lookup follows parent scopes. Nested calls may therefore interleave allocation without exposing a callee's parameter or local, and closures retain the correct shadow. Every value push checks the 1,024-slot stack. Expression, call, initializer, condition, loop, return, native, and DOM paths unwind to their entry depth on failure. Every string-pool entry point reserves a complete slice before publishing a token, binding, property, value, or DOM result. Failed global installation blocks queued scripts. Native function IDs travel with the value through stack, binding, property, argument, and return lanes. Canonical array-index writes grow the unsigned `length` lane through index 4,294,967,294, while 4,294,967,295 remains an ordinary property. Direct `length` assignment fails without mutation. Guest cases cover changing receivers, advancing keys, 1,100 plain assignments, transactional string-pool exhaustion across lexer, runtime, DOM, and global installation, native round trips, array limits, exact-full and near-full stack failures, failed-call non-entry, and same-run recovery. Array shrinking and truncation remain open. ADR 0218 records the earlier storage boundary, and ADR 0221 records the unsigned length correction. |
| Private adjacent C string literals | Observed/Partial | The private lexer consumes and decodes one string token into its 1,024-byte token field. A token may contain at most 1,023 decoded bytes; a longer token is consumed through its closing quote and receives `string literal is too long; split it into adjacent literals`. The parser writes neighboring string tokens directly into one null-terminated data object instead of truncating them in another token-sized buffer. Automatic expressions, file-scope pointer initializers, and persistent REPL declarations share the helper. Positive i386 contracts join two 700-byte tokens in every storage path and verify the complete 1,400-byte value. A negative contract joins enough valid tokens to cross the 8 MiB data limit and requires `data section overflow`. The active Browser number self-test depends on this path. Wide strings, decoded tokens longer than 1,023 bytes, literal pooling, and joined values beyond the data section remain open. This changes private JIT and AOT behavior without moving a build owner. ADR 0218 records the boundary. |
| Private record identity and typedef declarators | Observed/Partial | Private JIT, AOT, and persistent REPL parsing accepts tagged and anonymous record typedefs. One field parser computes both layouts and applies fixed-array, completion, and SIMD restrictions. The typedef table retains structure identity through alias chains and pointer aliases, so `.` and `->` use the right fields. A declaration may publish several value and pointer aliases, with independent pointer depth, within the existing sixteen-alias total. One-dimensional fixed-array aliases keep their positive count and element type through automatic, global, block-static, structure, class, and persistent REPL storage. Parameters decay to element pointers, while `sizeof` keeps the complete array size. Array members preserve complete size and record-element identity through direct or pointer access. Reads and writes can continue from an indexed record element, including when the outer record also comes from an array. Direct member addresses retain the selected storage: `&record.field` starts at the record object, while `&pointer->field` loads the pointee before adding the field offset. Persistent REPL rollback restores complete record and typedef state. Negative tests cover malformed declaration lists, capacity, incomplete record elements, unsized and multidimensional aliases, pointers to array aliases, a second array declarator, storage overflow, array returns, casts, and `new`, with same-process recovery. Function-pointer typedefs and broader declarator composition remain open. This changes private source acceptance without moving a build owner. ADR 0219 records record identity and member addresses; ADR 0220 records declaration lists and fixed-array aliases. |
| Private checked allocation and integer constants | Observed/Partial | Fixed array counts and strides must be positive, and their product may not exceed `0x7ffffffc`. Record layout checks each padding step, field addition, and final four-byte allocation alignment against the same ceiling. One cumulative local-frame helper covers arrays, records, SIMD values, scalars, multi-declarator statements, and function pointers, caps the frame at `0x7ffffff0`, and preserves zero-sized empty classes. Global and persistent REPL record or enum declarations check capacity before bytes and addresses are committed; a failed REPL declaration does not escape its transaction. Signed constant-expression addition, subtraction, multiplication, division, and negation reject overflow before evaluation; division by zero has its own diagnostic. An unsigned operand selects modulo-`2^32` arithmetic, and enum symbols retain that flag. Decimal and hexadecimal literals cover `UINT32_MAX` and reject larger values. Hexadecimal literals require at least one digit, and `u` or `U` counts inside the 95-character token limit. An explicit `INT_MAX` enum value is valid; only its implicit successor fails. Tests cover tagged, anonymous, standalone, class, local, global, and REPL layouts plus positive, negative, and same-process lexer recovery. Wider integer types, general C integer rank selection, and larger tokens remain open. This changes private JIT and AOT behavior without moving a build owner. ADR 0219 records the boundary. |
| Private scalar floating lvalues | Observed/Partial | Private CupidC preserves `float` and `double` object types across one-, two-, and three-dimensional fixed arrays in global, automatic, block-static, and persistent REPL storage. Each subscript scales by the remaining row size, uses typed SSE loads and stores at the leaf, and leaves enough metadata for unevaluated `sizeof(array[index])` to report the row without running the index. Depth-one floating pointers retain their pointee type through declarations, address expressions, returns, function and method array-parameter decay, dereference, subscripting, assignment, arithmetic compound assignment, floating increment or decrement, and correctly scaled direct pointer updates. Structure and class objects, object arrays, and object pointers preserve scalar floating fields and one-dimensional fixed floating field arrays. Assignment, compound assignment, and floating updates evaluate a derived destination once. Bounds, dimension products, and static or REPL capacity are checked before allocation. Positive execution contracts cover every storage class, matrices and cubes, pointer and function-returned-pointer access, selected element addresses, field access through objects and pointers, row `sizeof`, conversion in both floating directions, and pointer, index, or member updates. Negative contracts cover nonpositive and overflowing bounds, pointer depth greater than one, pointer-to-array types, bitwise compound assignment, indirect integer updates, incomplete array-row updates, and assignment through a pointer-valued floating field subscript. The five Browser number tables require the original one-dimensional slice. ADR 0210 records that first boundary, ADR 0215 records the expanded lvalue model, and ADR 0273 records derived floating updates. |
| Private decimal floating literals | Observed/Partial | Private CupidC converts decimal `float` and `double` tokens with a fixed 48-limb, 1536-bit unsigned workspace. It builds an exact integer ratio, determines the binary exponent, and rounds once to nearest with ties to even. An `f` or `F` suffix selects binary32 before rounding, so no binary64 double rounding occurs. Positive contracts cover equivalent decimal and exponent spellings, both halfway directions at both widths, long binary64 halfway strings, minimum subnormals, largest finite values, overflow to infinity, underflow, signed zero, extreme exponents, static payload bytes, runtime payloads, and differential probes against the host IEEE conversion. A numeric token may contain 95 characters including its suffix. Longer tokens are consumed in full, preserve the following delimiter, and receive `numeric literal exceeds 95 characters`. Missing exponent digits receive a separate diagnostic. Parser recovery retains the first lexer message in file-scope and function-body failures. Hexadecimal floating literals, `long double` literals, and tokens longer than 95 characters remain unsupported. This changes private JIT and AOT behavior without moving a build owner. ADR 0217 records the boundary. |
| Private packed SIMD values and fixed arrays | Observed/Partial | Matching `float4` and `double2` operands support direct `+`, `-`, `*`, and `/`. Fixed arrays with one, two, or three dimensions work in global, automatic, block-static, and persistent REPL storage. Declared rank is tracked separately from checked row and middle-slice byte strides, so a unit inner extent still leads to a final 16-byte vector leaf. Global, block-static, and persistent REPL objects receive their defined zero initialization. Leaves use unaligned-safe `MOVUPS` loads and stores, plain assignment, the four arithmetic compound assignments, and lane extraction after the final subscript. Every evaluated index runs once, row and vector `sizeof` keep their complete sizes without running an index, and adjacent objects remain intact. Every direct operator keeps the written left value in the machine destination, with exact byte contracts for ADD and MUL. MIN and MAX intrinsics preserve their second-operand result for NaN and equal signed-zero inputs. A both-NaN ADD or MUL may carry either written payload, depending on the processor or emulator; runtime checks accept only those inputs and report the choice. Positive execution contracts cover both vector widths, every storage class, all eight direct operations, all eight indexed compound operations, REPL persistence, unit inner extents, lane reads, known NaN payloads, pass-by-value fixed calls, XMM0 returns, and active feature-14 guest markers. Negative contracts cover mismatched vector types, scalar mixing, unsupported operators and compounds, invalid or overflowing bounds, incomplete row assignment and row expressions, SIMD pointers and address expressions, `new`, array parameters, record field arrays, variadic-tail SIMD values, unprototyped SIMD calls, and signature-erased function pointers. This changes private JIT and AOT behavior without moving a build owner. ADR 0216 records the first fixed-array boundary, ADR 0257 records multidimensional row descent, ADR 0294 records whole-vector updates, and ADR 0299 records fixed SIMD calls. |
| Private kernel binding signatures | Observed/Partial | Every one of the 557 private CupidC kernel bindings is checked against its local function-pointer declaration and publishes its result lane. A reviewed binding may also publish the existing `cc_function_pointer_signature_t`, including fixed parameter types and record identities, prototype state, the variadic boundary, and nested callback handles. Direct `SYM_KERNEL` calls then use the same conversion, 4-, 8-, and 16-byte cdecl slots, cleanup, arity, variadic promotion, callback compatibility, and result rules as other typed calls. The reviewed cohort contains console, string, port, all 50 `libm` bindings, and active `set_icon_drawer(int, void (*)(int, int))`. Public JIT and fixed-address AOT tests cover scalar conversions, mixed-width slots, variadic promotions, nested callback execution, mismatch diagnostics, malformed or corrupt descriptors, depth and capacity limits, rollback, and same-state recovery. The shared backing graph has 33 raw records, leaving the existing 32-record source budget after the built-in drawer descriptor is retained. Unreviewed entries keep source-width arguments through the named legacy result-only path. The result census remains 208 promoted integer, 41 unsigned-word, 25 `float`, 25 `double`, 19 character-pointer, eight other-pointer, and 231 `void` entries. ADRs 0193, 0221, and 0233 record the result table and completed embedded-program frontier; ADR 0332 records fixed native signature publication, and ADR 0333 records the active nested binding. |
| Private allocator binding ABI | Observed | The source contract compares all 557 binding registrations with their C function-pointer declarations and rejects an arity mismatch. `kmalloc` publishes one unsigned size parameter through a wrapper that supplies stable provenance to `kmalloc_debug`; the previous direct three-argument function assignment is gone. Public JIT and fixed-address AOT execution covers class and array allocation, zero initialization, access, `del`, and pointer reset through typed `kmalloc`, `memset`, and `kfree` bindings. The four-CPU frontier also requires `/bin/feature7_new_del.cc` to print its success marker and complete JIT execution. This changes private runtime correctness without moving build ownership. |
| Cross-process graphics render ownership | Observed/Partial | One PID-tagged handoff serializes desktop composition, retained window paint, the legacy frame pair, and fullscreen programs around the shared VGA back buffer and gfx2d state. Fullscreen entry waits for an in-flight desktop writer. Same-owner nesting lets a modal finish while a requester waits. IRQ-safe state transitions separate a pending request from exclusive entry, and process reaping releases abandoned ownership before PID reuse. The fixed frontier runs `gfxgui_test` through AOT and JIT, then exercises nested ownership through voluntary exit and remote kill. The exit leaves a generation-bound request that must skip the reused PID; the replacement owner is killed by its own foreign helper, and a final AOT run reuses that PID and renders. Window-mode dialogs re-resolve a stable ID after yields and validate ownership and surface dimensions under the paint lease. Resource slots become unreachable before their storage is freed. Raw gfx2d operations and borrowed registry pointers require an outer render scope. Fully published handles are not PID-tagged, so abrupt process death can still leak a finite pool slot. ADR 0261 records the boundary. |
| Private scalar floating increment and decrement | Observed | Prefix and postfix `++` and `--` add or subtract an exact one from scalar `float` and `double` lvalues. Direct locals, parameters, and globals use their symbol storage. Pointer dereferences, indexed elements, direct or pointer members, and members of indexed records keep one evaluated address through the load, arithmetic, and store. One helper covers expressions, standalone statement shortcuts, and `for` increments. It updates XMM0 through `ADDSS`, `SUBSS`, `ADDSD`, or `SUBSD`; postfix keeps the exact old payload in XMM2 until the replacement is stored. The complete-primary prefix path and a full lexer checkpoint let derived designators work in ordinary expressions and `for` fallback parsing. Negative and recovery contracts reject indirect integer updates, computed rvalues, `sizeof`, address-of, and incomplete array rows. `/bin/feature13_double.cc` retains `[feature13-update] PASS local=48 global=40 for=3 zero=0x80000000 nan=2` and adds `[feature13-indirect-update] PASS score=41 once=3 zero=0x80000000`. The guest then compiles `/bin/feature13_derived_aot.cc`, runs the resulting ELF, requires `[feature13-derived-aot] PASS score=41 once=2 zero=0x80000000`, and observes the loaded PID exit. This changes private JIT and AOT behavior without moving build ownership. ADR 0194 records direct variables, and ADR 0273 records derived lvalues. |
| Private mixed-width cdecl calls | Observed/Partial | Direct calls, object methods, and pointer methods share one four-byte-word permutation after left-to-right argument evaluation. `int`, `char`, pointers, function pointers, `float`, and method `self` use four-byte slots. `double` uses eight bytes with its low word first. A fixed `float4` or `double2` parameter uses one inline 16-byte slot in low-address word order. Callees advance later parameter offsets by those same widths, load vectors with `MOVUPS`, and return vectors in XMM0. Callers reclaim the complete outgoing area. Slots are packed at four-byte granularity; this private boundary does not promise the 16-byte call-site alignment required by the separate hosted ABI. Direct functions and methods with parsed fixed parameter types convert represented integer or `char` values to `float` or `double`, convert between floating widths, and truncate floating values for an `int` or `char` parameter before assigning the slot. Represented pointer categories and integer null forms can fill a pointer slot. A represented object pointer can fill a fixed `int` or `unsigned int` slot as one unchanged i386 word; narrow and floating destinations remain rejected. A parsed variadic tail widens `float` to `double` and promotes `char` to `int`; its fixed prefix may contain vectors, but a SIMD tail value is rejected. Unprototyped and function-pointer SIMD calls are rejected because their parameter signatures are not retained. SIMD function-pointer results receive a separate diagnostic. Focused JIT and AOT tests execute matching, alternating, and nested widths, direct and method forms, source-order side effects, all four raw vector words, pass-by-value mutation, const parameters, prototype-before-definition returns, exact cleanup, fixed-prefix variadics, and same-state recovery after each unsupported boundary. `/bin/feature13_double.cc` retains `[feature13-call] PASS checks=10`; `/bin/feature14_simd.cc` adds `[feature14-call] PASS float4=4 double2=2 nested=2 calls=6`. Aggregate values, SIMD variadic tails, signature-erased SIMD calls, and structure returns remain outside this private ABI slice. ADRs 0198, 0210, 0230, and 0299 record the boundary. |
| In-OS AOT executable output | Observed/Partial | Writer emits fixed-address ELF32 `ET_EXEC` code/data segments. `ccc /bin/ls.cc -o /home/cctest` produced an image that `exec` loaded, ran, and reaped without panic; systematic executable parity remains open. |
| Per-CPU pointer-output GNU assembly | Observed/Partial | GNU mode accepts one modifiable four-byte object or `void` pointer with `=r` for the exact `mov %%gs:0, %0` template. The frontend and IR preserve the pointer type and evaluate the destination once. The i386 emitter assigns EAX, asks the shared x86 model for an absolute GS load, and emits `65 A1 00 00 00 00` before the existing snapshot and store path. Positive contracts cover numeric and named templates with structure pointers, qualified referents, indirect destinations, and `void *`. Exact frontend failures cover top-level `const`, `_Atomic`, function pointers, unsupported constraints, matching pointer inputs, and clobbers. Two 54-byte object functions each decode 20 instructions, repeat byte for byte, roll back after partial template failure, and recover in the same job. The production `acpi.cc` and `mp_tables.cc` objects now use this path through the checked seed. ADR 0100 records the language boundary, ADR 0103 records their normal-build cutover, and ADR 0124 records their source rename. |
| Privileged-register GNU assembly | Observed/Partial | Checked-seed CupidC accepts an independent four-byte integer or data-pointer `r` input and a four-byte integer `c` input for exact control-register moves and RDMSR. It emits CR0, CR2, and CR4 reads; CR0, CR3, and CR4 writes; and the `=a`, `=d`, `c` RDMSR form without a host assembler. The exact object has seven functions in 199 text bytes, eight symbols, five sections, no relocations, and fingerprint `A3095253`. Shared decoding checks all seven privileged opcodes and surrounding register and memory traffic without executing them. Frontend, IR, and object negatives cover bad widths and types, function-pointer `r`, pointer `c`, fixed-register collisions, fixed EBX, `q`, unsupported directions, malformed clobbers, swapped RDMSR outputs, rollback, and recovery. `idt.cc`, `paging.cc`, and `lapic.cc` compile twice to byte-identical validated objects and now belong to the normal CupidC cohort. WRMSR, CR1, CR2 writes, arbitrary templates, and general clobbers remain open. ADR 0117 records the language boundary, and ADR 0123 records the production transfer. |
| EFLAGS restore GNU assembly | Observed/Partial | Checked-seed GNU mode accepts the exact volatile `pushl %0`, `popfl` template used twice by `simd_cpu_has_cpuid()`. It requires one non-atomic 32-bit integer `r` input, no outputs, and exactly one `cc` clobber. The frontend, Linear IR, and emitter validate the same frozen record. Emission consumes the evaluated input through EAX and produces the exact `58 50 9D` sequence through the shared x86 model, with balanced ESP and no relocation. Positive contracts cover deterministic lowering and object bytes. Negative contracts cover unrelated templates, missing, duplicate, or extra clobbers, fixed and matching inputs, rollback, and recovery. The complete frontend and IR suites pass 93 and 82 tests. The normal `kernel/cpu/simd.cc` recipe now uses the checked compiler. ADR 0160 records the boundary, ADR 0174 records seed carriage, and ADR 0180 records production ownership. |
| Kernel-entry BSS-clear GNU assembly | Observed/Partial | Checked-seed GNU mode accepts the operand-free volatile statement only as the direct first child of the external, prototyped `void _start(void)` body in `.text.start`. It requires EAX, ECX, EDI, and memory clobbers, visible external object declarations for `_bss_start` and `_kernel_end`, and no compiler-managed frame. Frontend statement depth and Linear IR body identity reject leading, label-wrapped, or otherwise nested copies. The checked seed accepts a nonzero, page-aligned stack top written as one through eight hexadecimal digits in the otherwise exact statement, and the emitter places that parsed value in `MOV ESP, imm32`. The active kernel source installs `0x01100000`. The represented statement loads the linker symbols through `R_386_32` relocations, derives the doubleword count, clears EAX, and emits CLD plus REP STOSD through the shared x86 model. The following `kmain()` call uses stack-base residue zero. A returning `kmain()` reaches `CLI`, `HLT`, and a backward branch instead of `leave; ret`. The 42-byte fixture proves `0x01100000`; a source negative rejects `0x01100001`, and a checked-seed regression compiles the aligned form twice. Frontend, IR, and object negatives also cover placement, prototype, frame, clobber, symbol, metadata, nesting, rollback, and recovery failures. Two checked-seed runs emit unchanged `kernel/core/kernel.cc` as the same 25,920-byte object with SHA-256 `ed42676ad0d7f16b1fb83442ead1b0082781324dca719104922099cee34b5ab0`. The normal recipe freezes its 63-header closure and uses the checked compiler. ADR 0175 records the original boundary, ADR 0179 records its first seed carriage, ADR 0180 records production ownership, ADR 0185 records the page-aligned immediate, ADR 0186 records the page-aligned seed carriage, and ADR 0187 records the active placement. |
| Fixed-register input/output overlap | Observed/Partial | Checked-seed GNU mode accepts an input fixed to the same register as one compatible write-only output without an early-clobber modifier. The input keeps its source constraint and names the shared output through `matching_output`. Frontend and Linear IR require the same fixed register, represented integer operands, and equal widths. They reject forged output indices, duplicate input ties, read/write-output overlap, independently colliding fixed inputs, and frozen same-width pointer, floating, or aggregate substitutions. The generic i386 emitter repeats the integer and width checks for a fixed tie, loads the input into the selected output register, and follows the established EBX-preserving output path. Numeric ties keep their existing rules. The unchanged CPUID statement in `kernel/cpu/simd.cc` loads its `a` leaf through the `=a` output register immediately before CPUID. Positive frontend, IR, and decoded-object contracts cover the metadata, ordering, numeric-tie regression, deterministic output, and recovery. Negative contracts cover wrong widths and types, duplicate ties, read/write outputs, incompatible frozen metadata, rollback, and same-job recovery. The complete Linear IR suite passes 82 tests. The normal recipe freezes its seven-header closure and uses the checked compiler. ADR 0168 records the overlap, ADR 0174 records its first seed carriage, ADR 0178 records the packed SSE2 boundary, ADR 0179 records complete source carriage, and ADR 0180 records production ownership. |
| Packed SSE2 GNU assembly | Observed/Partial | Checked-seed GNU mode accepts the six exact volatile statement shapes used by `simd_memcpy()`, `simd_memset32()`, `simd_blend_row()`, and `simd_add_rows()`. It requires zero outputs, the source's one, two, or five ordered `r` inputs, represented object or `void` pointers in pointer lanes, represented 32-bit integers in scalar lanes, and each exact memory plus XMM0 through XMM7 clobber set. Linear IR evaluates every input once in source order and repeats the frozen-record checks. The i386 emitter consumes the values through EAX, EDX, and the existing evaluation stack, then uses Cupid's shared x86 model for all loads, stores, broadcasts, unpacks, multiplies, adds, shifts, packing, and saturation. The focused object has six functions in 385 text bytes, seven symbols, five sections, and no relocations; every instruction decodes through the shared reader. Two complete checked-seed builds of unchanged `kernel/cpu/simd.cc` produce the same validated 8,768-byte object with SHA-256 `fd280c321b8eb38a90d4f0982d70b8df0364585e3da322eb2c9de722e071f8d4`. Positive and negative contracts cover exact source forms, clobbers, types, constraints, layout, bounded output, rollback, determinism, and recovery. The normal recipe uses this checked path, and CupidDis accepts its production object. ADR 0178 records the boundary, ADR 0179 records seed carriage, and ADR 0180 records production ownership. |
| Automatic aggregate initializer lowering | Observed/Partial | Hosted CupidC zeros one complete fixed automatic array, structure, or one-active-member union, then evaluates represented list leaves in source order. Nested direct member and array designators retain their semantic identities through `MEMBER_ADDRESS` and `ELEMENT_ADDRESS`. A union list owns one selected direct-member edge. Supported record-valued and eight-byte integer expression leaves copy through `STORE`, while narrow character-array strings copy exact retained bytes through `COPY_STRING`. The deterministic proof checks an eight-byte record with a four-byte nested string, a six-byte array with a three-byte string and zero tail, union member selection, `CLD`, `REP STOSB`, `REP MOVSB`, callee-saved registers, and transactional malformed-byte counts. The CupidC-built desktop object uses the established structure path, while unchanged Doom `info.cc` supplies the checked-seed union requirement. Explicit bit fields, repeated union-member overrides, Cupid class values, volatile or atomic aggregate subobjects, and floating scalar expression leaves remain open. |
| Block-scope compound literals | Observed/Partial | The shared frontend publishes one lvalue expression and initializer owner for each source site. Hosted IR initializes a stable persistent object at every evaluation. Aggregate lists use a second, target-private frame slot and one complete-object commit so initializer reads see the prior persistent value. Narrow string roots zero and copy directly into the persistent array. Contracts cover represented scalar, inferred-bound array, supported structure, one-active-member union, and string literals, member and index postfix use, address-taking, backward-goto reevaluation and two-member aliasing, unevaluated `sizeof`, the variable-length type-name rejection, malformed ownership, repeat lowering and emission, and the unchanged preprocessor call. Static-duration literals, variable-length objects, Cupid classes, the named automatic aggregate backward-jump alias case, and the existing wide, floating, volatile, atomic, bit-field, and alignment boundaries remain open. No production C object uses this path. |
| Runtime narrow strings | Observed/Partial | `STRING_LITERAL_ADDRESS` retains a runtime string expression identity. `COPY_STRING` retains a semantic initializer identity and consumes a checked character-array destination after full-object zeroing. The i386 emitter creates one deterministic local `.LCn` object per runtime use, emits `R_386_32` with addend zero, and copies exact retained bytes with `CLD` plus `REP MOVSB` while preserving ESI and EDI. The object proof has four functions, four literals, nine symbols, four text relocations, and 19 exact `.rodata` bytes. It covers a nested string leaf, a larger zero-tailed array, normal pointer decay, and a string compound literal. Production e1000 and desktop code now use runtime strings. Wide strings, literal pooling, and static-duration compound literals remain open. |
| Block-static object emission | Observed/Partial | Hosted CupidC validates constant block-static initializer roots without publishing runtime stores. The emitter assigns local `.LBS<absolute-index>.<name>` object symbols, reuses `.rodata`, `.data`, and `.bss` placement, and emits runtime addresses with `R_386_32` instead of EBP slots. The exact proof has eleven block statics, section sizes of 21, 56, and 4 bytes, and sixteen checked relocations. It covers shadowing, unused and unreachable storage, aggregates, strings, linked and unresolved addresses, repeat emission, rollback, and same-job recovery. Eight-byte integer block statics can now be loaded through the wide snapshot path. The CupidC-built desktop object uses this path. ADR 0196 adds checked address initializers between block-static objects; runtime offsets, integer detours, and unsupported object categories remain open. |
| Structure values and fixed i386 cdecl ABI | Observed/Partial | Hosted IR and object emission cover complete supported structures through lvalue snapshots, copies, value-preserving assignment, conditional selection, whole-record expression initialization, discard, fixed direct and indirect arguments, and returns. Each IR structure value occupies one abstract handle backed by an instruction-owned frame temporary where a snapshot or call result needs storage. The emitter uses `CLD` plus `REP MOVSB` while preserving ESI and EDI. Structure arguments occupy inline stack spans rounded to four bytes, with deterministic zero padding. Structure returns use a hidden pointer at `EBP + 8`; explicit parameters begin at `EBP + 12`, EAX repeats the pointer, and shared x86 form selection emits `RET 4`. Supported structures are complete, have target alignment no greater than four, and have no stored `volatile` or `_Atomic` subobject. The CupidC-built socket and desktop objects use this path. Unions, Cupid classes, array values, over-aligned structures, structure-valued ellipsis arguments, and atomic aggregate access remain open. Direct and indirect calls align ESP to sixteen bytes before `CALL`; represented scalar calls use their target cdecl widths and ABI result registers. |
| Eight-byte integer values and i386 cdecl ABI | Observed/Partial | Hosted IR and object emission cover full-width constants, matching conditional arms, fixed direct and indirect call results, object access, initialization, plain and chained assignment, all ten compound assignments, prefix and postfix update, declared parameters, named call arguments, signed or unsigned ellipsis and unprototyped-call arguments, non-atomic variadic reads, discard, casts to `void`, returns, addition, subtraction, multiplication, division, remainder, unary plus, unary minus, bitwise complement, shifts, AND, OR, XOR, all six comparisons, logical operators, conditional selection, structured scalar conditions, signed and unsigned switch dispatch, explicit represented-to-wide casts, same-rank signed-to-unsigned conversion, GNU wide-enum promotion, and conversion to or from represented integer widths. Each value occupies one abstract handle backed by an instruction-owned eight-byte frame snapshot. File objects, block statics, fixed automatics, pointer dereferences, ordinary members, indexed elements, and wide `va_arg` reads use snapshot copies. Each call owns the actual post-conversion type slice used to place a declared or undeclared wide argument in eight cdecl stack bytes. The low word precedes the high word in the aligned outgoing area. Calls snapshot EAX and EDX on return, and returns restore the same pair. Mutation evaluates the lvalue address once and performs one semantic load and store. The operation oracle runs every defined shift count from 0 through 63, mixed-signedness and wide-enum bitwise cases, carry, borrow, unsigned wrap, unary identities, multiplication cross terms, signed and unsigned quotient/remainder boundaries, every represented narrowing lane, signed and unsigned widening, same-width assignment conversion, and high-word Boolean truth. Transactional negatives reject malformed operation and call metadata, reverse same-rank usual arithmetic conversion, and promotion to the wrong enum-compatible type. Full-body guards bind active little-endian, preprocessor magnitude, comparison, condition, assembler arithmetic, frontend quotient/remainder, X25519 multiplication, and X25519 carry requirements. The CupidC-built socket and TCP objects use this production path. Atomic and aggregate call or read forms remain open. Floating transport and default argument promotion follow ADRs 0076 and 0077, while same-kind unary and binary arithmetic follows ADR 0079. Static binary32, binary64, and bounded long-double initializer conversion to or from represented eight-byte integers follows the floating scalar path. Runtime arithmetic, all six comparisons, and conditional selection also convert signed or unsigned eight-byte integers to `long double`, `float`, or `double` through the usual arithmetic rules. Cast and assignment conversion accept the same wide inputs for either ordinary floating width. The `float` and `double` path uses 64-bit x87 `FILD`, corrects unsigned values above 2^63, and stores at the requested width. Mixed arithmetic compound assignment now converts a wide integer lvalue back from `float`, `double`, or `long double`, and converts a wide integer right operand to the floating type of the computation. Atomic floating compound assignment and atomic or long-double increment and decrement remain open. ADR 0288 records the runtime integer and long-double boundary, ADR 0289 records the corresponding `float` and `double` boundary, and ADR 0296 records mixed arithmetic compound assignment. |
| Wide integer multiplication | Observed/Partial | Linear IR accepts signed or unsigned eight-byte multiplication after the frontend applies the usual arithmetic conversions. The i386 emitter computes the low-word product with `MUL`, adds both cross-word products from `IMUL`, and stores the modulo-2^64 result in a fresh snapshot. The exact object has 1,103 text bytes, fingerprint `E357BE84`, seven symbols including the null symbol, and no relocations. Its decoder finds seven `MUL`, fourteen `IMUL`, six returns, and no call or divide. The execution oracle covers zero, identity, carry, cross-word contribution, high-bit wrap, defined signed products, mixed signedness, narrow conversion, chaining, ABI state, and snapshot reuse. ADR 0074 reuses this operation for wide `*=`. |
| Wide integer division and remainder | Observed/Partial | Linear IR accepts signed and unsigned eight-byte quotient and remainder operations after the usual arithmetic conversions. The i386 emitter uses a fixed 64-step restoring loop over private 40-byte scratch, converts signed operands to magnitudes, then applies the quotient sign from both operands or the remainder sign from the dividend. Each result receives a fresh snapshot. The exact object has 4,775 text bytes, fingerprint `55F1A495`, twelve symbols including the null symbol, and no relocations. It contains eleven functions and thirteen generated loops. Shared decoding locks 1,424 instructions, the carry/compare/subtract branch topology, and zero `CALL`, `DIV`, or `IDIV` instructions. Thirty-three defined execution checks cover unsigned boundaries, all four signed sign pairings, `INT64_MIN` with a safe divisor, mixed and narrow conversion, chaining, input reuse, cdecl state, rollback, and deterministic repeat emission. Division by zero and `INT64_MIN / -1` or `% -1` are C undefined behavior; CupidC promises neither a result nor a trap for those inputs. ADR 0074 reuses these operations for wide `/=` and `%=`. |
| Wide integer mutation | Observed/Partial | Linear IR and i386 object emission accept all ten compound assignments and signed or unsigned prefix and postfix update for non-atomic eight-byte integer objects. Lowering evaluates the address once, loads one snapshot, applies the existing wide conversion and operation path, and stores one snapshot. Postfix update derives the old value without a second load. The unchanged X25519 `fe_carry` body guards active `+=` and `&=` requirements, and the checked-seed X25519 object uses that production path. The focused fixture publishes 15 functions and 225 exact IR instructions. Its deterministic object has 17 functions in 4,410 text bytes, fingerprint `4B337038`, 18 symbols including the null symbol, and no relocations. The execution oracle checks every compound operator, signed and unsigned updates, postfix snapshot preservation, one-time indexed evaluation, volatile access, cdecl state, rejection rollback, and same-job recovery. Boolean and atomic mutation remain open. Both checked compiler stages build the contract; the host-built copy is an optional oracle. |
| Scalar and wide-integer variadic calls and callees | Observed/Partial | Hosted CupidC applies lvalue conversion, array and function decay, and integer promotion and `float` to `double` promotion as required, then lowers direct or indirect calls with four-byte integer and pointer arguments, signed or unsigned eight-byte integer arguments, existing `double` values, source `float` values promoted to `double`, and twelve-byte `long double` values. Each call instruction keeps the actual count and indexes its packed, source-ordered post-conversion type slice. The emitter uses both records for cdecl sizing and order, saved indirect callees, alignment, and cleanup. GNU C mode adds a target `char *` cursor with explicit start, argument, copy, and end operations. Callees can read non-atomic pointers, four-byte signed or unsigned integer and enum types, signed or unsigned eight-byte integers and enums, `double`, and `long double`. Eight-byte reads advance by eight, while `va_arg(long double)` copies and advances by twelve. Focused contracts cover direct and indirect calls, nested and zero-argument metadata, successive values, copied cursors, deterministic ELF32 output, execution, malformed slices, constrained storage, and recovery. Production e1000 and desktop logging use the represented variadic call path. Atomic cursors and reads and aggregate transport or reads remain open. `va_arg(float)` remains invalid C because the caller supplies `double`. |
| Empty identifier-list functions and unprototyped calls | Observed/Partial | Hosted CupidC accepts zero-parameter definitions written with `()` without turning them into prototypes. Direct and indirect calls through function types without prototypes apply default argument promotions to every argument and retain the actual count and post-conversion type slice through IR and emission. The ABI accepts represented four-byte integers and pointers, signed or unsigned eight-byte integers, existing `double` values, and source `float` values promoted to `double`. The original contracts cover narrow promotion, pointer lvalue conversion, function decay, zero-argument and promoted calls, exact diagnostics, 20 IR instructions, 181 deterministic text bytes, five named symbols, two direct-call relocations, and sixteen-byte call alignment. The later contracts add direct and indirect eight-byte calls, nested metadata order, cdecl placement, exact cleanup, and execution oracles. Nonempty identifier lists, aggregate arguments without declared parameter types, implicit function declarations, and production ownership remain open. |
| Block-scope record tags | Observed/Partial | Hosted CupidC gives block `struct` and `union` tags lexical identity. It supports forward declarations, same-scope completion, ordinary references, anonymous definitions with declarators, nested shadowing, scope expiry, and restoration of a hidden outer tag. A record tag declared in a function definition's parameter list shares the outer body scope and expires after that definition. Tag-only declarations accept the represented `typedef`, `extern`, `static`, `auto`, and `register` spellings, or a represented type qualifier, when they introduce a tag, retain source order, and create no runtime binding. An empty declaration with storage or type qualification cannot merely name a visible tag. A `for` initializer may use a visible tag or an anonymous record for its object, but cannot introduce a named tag or omit the object. Focused contracts cover ten deterministic IR instructions; 91 text bytes with fingerprint `8C3E7E1C`; seven symbols; and four exact relocations, including the text reference to `packs` and its three string references across all 43 read-only bytes. Block enums in record members are covered by ADR 0062. The CupidC-built desktop object uses local record tags. Broader ownership and self-hosting remain open. |
| Block-scope enum declarations | Observed/Partial | Block enums publish source-ordered lexical enumerator bindings with evaluated target values and final identifier types. Earlier enumerators feed later integer constant expressions, nested tags and constants shadow and restore, enum-typed objects retain stable graph identity, and an anonymous enum can share a `for` scope with its object. Definitions work in declarations, record members, function-definition parameter lists, and block type names. A function prefix or an expression or initializer owner records the exact activation point. IR validates those events in lexical source order before runtime lowering, including case values, loop headers, variadic reads, aggregate designators, and compound literals. Represented uses lower to `INTEGER` without runtime declaration work or storage. Enum and direct-literal ELF32 controls are byte-identical and contain no enumerator symbol or relocation. Active-source guards pin the definitions in `kernel/gui/desktop.cc` and `kernel/lang/shell.cc`. The checked-seed desktop object now carries the production use. Exact failures cover duplicates, conflicts with parameters and initializer-owning objects, use before declaration, expired tags and constants, loop expiry, address-taking, malformed ownership metadata, and a referenced wide GNU value. ADR 0061 records the binding model, and ADR 0062 records nested definitions and activation ownership. |
| Block-scope extern objects | Observed/Partial | Hosted CupidC gives each block `extern` object a lexical alias and one canonical linked identity. Compatible repeats coalesce, incomplete arrays may be completed, visible internal linkage is preserved, hidden file declarations stay hidden, and a later file declaration can publish a block-introduced external entity. Declarations emit no IR and reserve no automatic storage; uses lower through `FILE_ADDRESS`. The exact Doom `d_main.cc` profile parses completely. The object proof has 15 text bytes, three symbols, one undefined object, and one `R_386_32` relocation at text offset 4. Initializers, `for` initializers, incompatible repeats, production ownership, and self-hosting remain open. ADR 0058 records the model. |
| Block-scope typedefs | Observed/Partial | Hosted CupidC gives each block typedef a lexical ordinary-name binding and stable graph type. Multiple declarators, exact same-type repeats, record aliases, function aliases, typedef and object shadowing, scope restoration, and a nested alias that hides a parameter are covered. An alias has no initializer, linked identity, frame slot, IR instruction, ELF symbol, or relocation. Focused negatives cover initializers, incompatible types, compatible but non-identical arrays, object and parameter conflicts, `for` initializers, expression use, and expired names. The eight active Toolchain declarations remain unchanged, and the object proof is byte-identical to spelling the underlying type directly. Production ownership and self-hosting remain open. ADR 0059 records the model. |
| Block-scope function declarations | Observed/Partial | Hosted CupidC gives each block function name a lexical alias to one canonical linked function. Plain and `extern` spellings are accepted. A visible prior declaration contributes to the later alias's composite type, while an expired sibling declaration does not strengthen the type seen in a later block. A visible file-scope `static` keeps internal linkage, a hidden external stays out of file lookup, and a later file declaration can publish it. Declarations emit no IR or storage. Focused contracts cover 15 function declarations, 14 exact failures, external and internal direct calls, an old-style sibling call, a function address, no declaration-owned local address, and byte-identical ELF32 output against equivalent file-scope declarations. The object has three defined functions, one undefined function, two `R_386_PC32` relocations with addend `-4`, and one `R_386_32` relocation with addend zero. Active-source guards pin all 27 declarations across nine files. Block declaration attributes, nested definitions, production ownership, and self-hosting remain open. ADR 0060 records the model. |
| C and Cupid language surface | Required/Partial | The audit covers 32 assembly sources, 302 headers, 414 Cupid C files, and no ordinary C translation unit, for 748 active inputs. Required C includes structs/unions/enums, callbacks, bit-fields, static assertions, 64-bit integers, float/double, variadics, designated/partial initialization, and full control/expression semantics. Cupid mode maps `U0`, `U8` through `U64`, `I8` through `I64`, `Bool`, `bool`, `float4`, and `double2` into the shared target type graph. The hosted driver now exposes that mode as `--cupid` for both preprocessing and parsing. It composes with `--gnu`, conflicts with Doom compatibility, and leaves C11 as the default. The active `simd_intrin.h` declaration surface compiles unchanged through the public option. Cupid mode also exercises class/new/del, reg/noreg, `#exe`, native asm blocks, and production browser-scale globals/includes. C11 mode leaves the Cupid spellings available as ordinary identifiers. Current parser support is useful but not conformance-complete. |
| Preprocessing and includes | Required/Partial | Active tracked source uses exactly 2,220 direct quoted and 283 direct angle includes across 712 C-family inputs, with zero macro operands. It also uses forced Doom compatibility headers, nested conditionals, guarded recursion, 210 function-like definitions, 13 variadic definitions, 15 stringify operators, 13 paste operators including six GNU comma elisions, `__FILE__` and `__LINE__`, one once pragma, four pack pragmas, and one Cupid `#exe` block. The freestanding operation owns translation phases, configured and source macros, C11 conditionals and reproducible predefined macros, dual presumed and physical locations, direct and macro-expanded include operands, forced and cache-aware traversal, canonical once identity, pack state, and typed `#exe` markers. The checked manifest runs 403 tracked profile executions under twelve exact profiles and covers four generated kernel roots separately. The target set contains 38 ordinary strict Linux roots, nine strict Windows roots, one freestanding Windows root, a two-source strict kernel bridge, and three GNU runtime roots. Only the bridge can search `/kernel/lang`; every request uses checked declarations, a four-byte pointer fact, and no host system include search. The audit pins the source set, object-contract input, self-host link recipe, Windows probe inputs, user ABI contract inputs, artifact-size policy contract, and Toolchain manifest contract. Twenty-two browser fragments retain their owner, two delivered headers have no invented standalone context, and no hosted root is deferred. Named GNU variadics, numeric line-marker semantics, wider external hosted-runtime/header integration, and deeper kernel integration remain. |
| Typed-tape declaration frontend | Required/Partial | `ctool_c_parse` consumes the immutable preprocessing tape and publishes the ADR 0013 type graph and i386 layouts with immutable bindings, definitions, labels, initializer forests, functions, statements, expressions, and child tables. It covers explicit and tentative file objects, automatic and static initializer lists, block-scope compound literals, block `struct` and `union` tags, block `extern` object aliases, block typedefs, block function aliases, block enum definitions at every represented declaration and type-name placement, direct designators, linked object or function addresses with checked target-byte addends, typed scalar and aggregate flow, structured control flow, direct `goto`, calls, casts, integer and pointer expressions, conditionals, comma expressions, assignments, updates, four-byte, wide-integer, and floating variadic cursor builtins, empty identifier-list definitions, and calls without prototypes. Floating expressions include bounded finite normal decimal long-double literals, explicit and assignment conversion among `float`, `double`, and automatic `long double`, unary plus and minus, addition, subtraction, multiplication, division, all six matching or mixed long-double comparisons, unary `!`, `&&`, `||`, the controlling operand of `?:`, the conditions of `if`, `while`, `do`, and `for`, and conversion to `_Bool`. Modifiable non-atomic `float` and `double` lvalues accept prefix and postfix increment and decrement. Atomic floating and `long double` updates retain focused diagnostics. GNU mode publishes immutable assembly records for the unchanged CSPRNG statements, operand-free function statements, the exact per-CPU pointer-output load, all eight width-aware port-I/O helpers, and one-, two-, and four-byte integer atomic load, store, exchange, fetch-add, and fetch-or operations with constant memory orders. Operand-bearing forms accept one to four register outputs, one-digit matching inputs with one tie per output, the independent `a` and `d` inputs used by the active port forms, and the active `+c`, `+S`, and `+D` read/write operands. The port `a` inputs and `=a` outputs retain their 8-bit, 16-bit, or 32-bit represented types; `=b`, `=c`, and `=d` remain 32-bit outputs. The exact INSW form accepts one `memory` clobber. One modifiable four-byte object or `void` pointer may use `=r` for `mov %%gs:0, %0`; general matching pointer inputs remain open. Basic statements and extended statements with an empty output list are implicitly volatile and own empty operand slices. Ellipsis arguments and every argument without a declared parameter type receive lvalue conversion, array and function decay, and integer promotion and `float` to `double` promotion as required. Signed and unsigned eight-byte integers use eight bytes, while `long double` uses twelve. Non-atomic file-scope and block-static scalars, fixed arrays, and complete records accept implicit zero initialization for their `long double` leaves. An explicit leaf accepts a represented integer constant expression or a bounded decimal `L` literal with parentheses and unary signs. Runtime casts, assignments, arguments, and returns convert between `long double` and signed or unsigned integers at 8, 16, 32, and 64 bits. Casts, assignment conversion, arithmetic, all six comparisons, and conditional selection also convert every represented value integer or enum to `float` or `double` when that is the floating common type. The runtime `long double` operators apply the same usual arithmetic rule. Only the selected conditional arm is converted. All four arithmetic compound operators accept a represented integer and a floating operand in either lvalue direction. They compute at the floating common type, convert the result back to the left type, and evaluate the destination once. Represented integer bit fields use the same rule. Static initializer conversion covers those integer widths, `_Bool`, plain `char`, and an enum whose compatible integer type has the represented target layout. Integer destinations other than `_Bool` truncate toward zero before the range check; `_Bool` tests the original floating value. The audit classifies 646 active direct designators across 19 files and 51 variadic declarations. Unchanged `kernel/gui/gui_themes.cc` and `kernel/fs/ramfs.cc` pin large active initializers. The exact Doom profile parses all of `kernel/doom/src/d_main.cc`, including its anonymous block-static `packs` record and two local external arrays. The checked-seed C11 standalone sweep passes 161 of 164 active non-Doom headers; `scheduler.h`, `simd_intrin.h`, and the macro-driven exact-decimal test fixture retain exact C11-profile failures. The checked seed parses all 29 declarations in unchanged `simd_intrin.h` under the Cupid profile through native sized scalar and vector type specifiers. All twelve Toolchain implementation roots parse completely under `HOSTED_I386_LINUX`. Narrow runtime strings lower through ADR 0053, scalar variadic calls through ADR 0054, scalar variadic callees through ADR 0055, empty identifier-list definitions through ADR 0056, block record tags through ADR 0057, block external objects through ADR 0058, block typedefs through ADR 0059, block function declarations through ADR 0060, declaration-position block enums through ADR 0061, nested block enum definitions through ADR 0062, wide integer variadic calls and reads through ADR 0075, floating transport through ADR 0076, floating default argument promotion through ADR 0077, floating arithmetic through ADR 0079, floating width conversion through ADR 0091, the per-CPU pointer output through ADR 0100, active integer atomics through ADR 0101 and ADR 0107, and port I/O through ADR 0105. ADR 0199 records long-double comparisons, ADR 0202 records floating truth, ADR 0251 records exact static long-double data, ADR 0253 records runtime conversions between `long double` and integers, and ADR 0254 records static initializer conversion. ADR 0255 records static control folding and finite floating-width conversion. ADR 0256 records canonical x87 payloads and special-value conversion. ADR 0260 records static long-double arithmetic. ADR 0263 records hosted floating updates. ADR 0288 records runtime integer and long-double usual conversions. ADR 0289 records wide integer conversion and usual arithmetic with `float` and `double`. ADR 0293 records exact decimal `float` and `double` literals. ADR 0296 records mixed arithmetic compound assignment. Namespace and member lookup remain linear. Chained or overriding designators, promoted anonymous-member designators, union and Cupid class lists, remaining address forms, broader GNU assembly forms and attributes, nonempty identifier-list definitions, nested function definitions, decimal long-double subnormals and long-double decimal ratios beyond the bounded parser, remaining floating-to-wide conversions, atomic floating compound assignment, atomic and long-double increment or decrement, static-duration compound literals, variable-length arrays, pointer and eight-byte atomics, runtime memory orders, atomic cursors and reads, aggregate variadic reads, the remaining AST and IR, general code generation, and broader production integration remain open. |
| Immutable type graph and i386 object layout | Required/Partial | One freestanding `ctool_c_layout_types` operation consumes immutable indexed type/member/parameter arrays and publishes stable, request-ordered job-owned layouts. It fixes signed-char ILP32 scalar, pointer, vector, function-marker, aligned-wrapper, qualified-wrapper, array, struct, union, class, bit-field, flexible-array, packed, and explicit-alignment representation to the Cupid target. Enum representation is deliberately indirect: size, alignment, and signedness copy the frontend-selected compatible integer type. Manual active-source fixtures select signed `int`; the source-driven frontend selects unsigned `int` for both nonnegative FAT-closure enums and signed `int` or signed `long long` for contracted mixed cases. Separate positive contracts pin a synthetic signed-`long long`-compatible atomic enum at `8/8`, a direct atomic pointer at `4/4`, and an exact-16 aligned incomplete array at size zero with incomplete-object state. `QUALIFIED` preserves representation while giving a nominal type a distinct qualified identity without cloning a record slice; this keeps `const T *` distinct from `T * const`. Atomic `long long`/`double` have an eight-byte target minimum. Atomic identity propagates through `QUALIFIED` and `ALIGNED`, but the minimum is applied only when a node introduces `_Atomic`; a later exact `ALIGNED` wrapper may lower alignment, and a later non-atomic `QUALIFIED` wrapper copies it unchanged. Aggregate atomics introduced through either wrapper remain explicit unsupported input. GCC/Clang oracles pin aligned `int` `1 -> atomic 4 -> realigned 1` and aligned `long long` `1 -> atomic 8 -> realigned 1`. An iterative strong-edge walk handles arbitrary graph order and diagnoses by-value cycles without host recursion. Cached per-type `_Bool` identity, active-atomic state, and atomic-minimum facts keep bit-field/member work constant and the operation `O(types + members)`; the scale contract chains 4,096 wrappers above `_Bool` and lays out 4,096 fields twice. Per-member pack caps come from the first declaration-specifier token. A non-atomic aligned wrapper preserves the exact effective typedef/type-attribute alignment and may lower or raise the wrapped type; explicit record alignment only raises its computed result. Layout owns final-structure placement for a flexible array, while the frontend owns the more-than-one-named-member rule, including promoted names from anonymous records. Independent manual contracts pin all 54 FAT16 member offsets and active Doom/process/syscall/`e1000_rx_desc_t`/per-CPU shapes; the declaration frontend reproduces the FAT oracles from unchanged source. The shared layout operation serves the active graph across 250 CupidC participations. ADR 0181 records the latest production handoff. Broader layout coverage and self-hosting remain open. |
| Type checking and ABI | Required/Partial | The contract is i386 ILP32, signed plain char, cdecl, 16-byte call alignment, and ELF32 `ET_REL`. The shared hosted path represents one-, two-, four-, and eight-byte integers; object and function pointers; same-kind `float` and `double`; supported structures; locals and static objects; initialization; assignment and mutation; control flow; variadic and unprototyped calls; and the documented scalar and structure cdecl boundaries. Narrow values are canonicalized at loads and results, wide integers use EDX:EAX snapshots, floating results use x87 `ST0`, structure returns use a hidden pointer, static addresses use `R_386_32`, and direct calls use `R_386_PC32` with addend `-4`. GNU integer atomic load, store, exchange, fetch-add, and fetch-or preserve one-, two-, and four-byte widths and constant memory orders through i386 emission. The fetch-or CAS loop preserves EBX and retries from the current memory value. The execution model checks old results, memory updates, signedness, wraparound, cdecl state, operand evaluation, and injected contention. Atomic cursors and variadic reads, pointer and eight-byte atomics, runtime orders, aggregate values without declared parameter types, unions and Cupid classes, array values, over-aligned or atomic aggregates, Boolean mutation, narrow-storage bit fields, partial volatile bit-field mutation, weak symbols, section attributes, broader volatile MMIO behavior, and complete expression and statement lowering remain open. |
| Diagnostics | Partial | The shared preprocessing, declaration, IR, and object operations carry effective presumed and immutable physical locations. Their failures are transactional, retain one precise structured diagnostic, rewind allocations made during the operation, and support same-job recovery. Contracts cover invalid frozen graphs, unsupported statements, expressions, conversions, and ABIs, resource limits, output rollback, and recovery. The private compiler still has `CC_MAX_ERRORS` one, and broader statement, type, and backend diagnostic coverage remains incomplete. |
| Typed AST and linear IR | Required/Partial | The production kernel compiler still emits machine code during parsing. Public `ctool_c_lower_ir` consumes a frozen frontend unit and publishes immutable function and instruction slices. The abstract stack distinguishes addresses from scalar and structure values, while instructions retain semantic types, operations, conversions, dual locations, frontend identities, and checked branch targets. Represented values cover narrow and wide integers, same-kind floating values, bounded decimal long-double constants, matching or mixed long-double comparisons, pointers, supported structures, storage, initialization, mutation, control flow, calls, variadics, discard, and returns. Static long-double initializer records carry the 64-bit significand and 16-bit sign and exponent through scalar and aggregate leaves; validation accepts canonical x87 zero, subnormal, normal, infinity, and NaN classes and rejects malformed explicit-bit encodings. A static `INTEGER` leaf must unwrap either to a primitive with a recognized standard integer kind and Cupid's canonical target size, signedness, and alignment, or to an enum whose compatible type has a recognized standard integer kind. Wrapper and base representations must match on size, signedness, integer, object, and completeness flags. The enum, its unwrapped base, and its compatible type must agree on those five fields and on alignment. A `QUALIFIED` node copies referenced alignment unless it introduces `_Atomic`. An atomic introduction at any layer raises alignment to at least the target atomic alignment. An `ALIGNED` node requires an explicit, nonzero power-of-two alignment and may lower the referenced alignment. `_Bool` has one payload bit; other kinds use their full target widths. Stored bits must fit that width, and leaves may carry no floating, expression, string, address, or list metadata. Floating logical-not and zero-branch instructions retain their input width, and floating conversion to `_Bool` uses the same typed path. Runtime conversions between `long double` and signed or unsigned 8, 16, 32, or 64-bit integers keep exact source and destination types. Integer-to-`float` or `double` conversions accept the same represented integer widths for casts and assignment conversion. Runtime arithmetic, all six comparisons, conditional selection, and the four arithmetic compound operators retain a usual-arithmetic conversion from every represented value integer or enum to the floating common type; only the selected conditional arm is converted. Mixed compound lowering duplicates the destination address, converts the loaded left value to the floating computation type, performs the operation, converts back to the left type, and stores once. Represented integer bit fields keep the same order around extraction and storage. A focused 67-function IR fixture locks conversion and operator inventory, branch locality, mixed compound ordering, repeat determinism, malformed metadata rejection, allocation failure, and same-job recovery. Atomic floating inputs remain an exact unsupported case. Assembly records own ordered output and input slices, including an empty slice for operand-free statements. Four atomic instructions retain the evaluated pointer type, unqualified integer object type, width, and constant order; whole-unit validation checks reachable and unreachable records before lowering. Canonical x87 zero, subnormal, normal, infinity, and NaN payloads pass the frontend, Linear IR, and object boundaries. Binary32 and binary64 infinities keep their sign when widened, and every NaN uses the canonical quiet payload. Static long-double arithmetic arrives as an 85-node initializer forest with 80 list edges and no runtime function, instruction, argument-type, or file-assembly record. Decimal long-double subnormals and long-double decimal ratios beyond the bounded parser, other floating-to-wide conversions, atomic floating compound assignment, atomic and long-double increment or decrement, aggregate arguments without declared parameter types, atomic cursors and variadic reads, pointer and eight-byte atomics, runtime orders, aggregate variadics, unions, Cupid classes, array values, over-aligned and atomic aggregates, Boolean mutation, narrow or partial volatile bit-field mutation, computed `goto`, GNU label addresses, broader GNU assembly, complete C and Cupid coverage, and broader production integration remain open. ADR 0251 records exact static long-double initializer metadata. ADR 0253 records runtime conversions between `long double` and integers. ADR 0254 records static initializer conversion and integer-leaf validation. ADR 0255 records static control folding and finite floating-width conversion. ADR 0256 records canonical x87 payloads and special-value conversion. ADR 0260 records static long-double arithmetic. ADR 0263 records hosted floating updates. ADR 0288 records runtime integer and long-double usual conversions. ADR 0289 records wide integer conversion and usual arithmetic with `float` and `double`. ADR 0293 records exact decimal `float` and `double` literals. ADR 0296 records mixed arithmetic compound assignment. |
| Deterministic ELF32 `ET_REL` output | Required/Partial | `ctool_c_emit_object` consumes the frozen typed translation unit and emits deterministic i386 `ET_REL` through the shared writer. It accepts represented static data and functions in one unit. Non-atomic file-scope and block-static scalars, fixed arrays, and complete records may contain `long double` leaves initialized from a represented integer constant expression or a bounded decimal `L` literal. Each twelve-byte leaf keeps two padding bytes zero. All-zero payloads use `.bss`, mutable nonzero payloads use `.data`, const nonzero payloads use `.rodata`, and references retain direct-symbol `R_386_32` relocations. Defined functions receive local or global `STT_FUNC` symbols with exact offsets and sizes. Code emission uses the shared x86 encoder for cdecl frames, parameter, local, file-object, ordinary member, and bit-field loads; initializer, assignment, compound, and update stores; value or address duplication; represented arithmetic, integer unary operations, represented integer conversions, same-width pointer casts, shifts, integer, SSE, and x87 predicates, short-circuit branches, statement selection, loops, switch dispatch, nearest-target control, and multiple returns; and direct or register-indirect calls. Represented operand-bearing GNU assembly reserves fixed registers before general outputs, preserves EBX in private frame storage, and snapshots results before stores. Operand-free statements need no frame slot or EBX traffic. The shared x86 model emits RDTSC, CPUID, RDRAND, SETC, PAUSE, NOP, STI, HLT, CLI, CLD, SFENCE, and FNINIT for the represented templates. Supported structure loads and stores use `CLD` plus `REP MOVSB` while preserving ESI and EDI. Calls with structures copy a zero-padded outgoing object area, and structure returns use an instruction-owned result slot plus a hidden return pointer. Referenced represented scalars receive target-sized EBP-relative slots. Referenced fixed arrays and structures receive target-sized slots with target alignment up to four bytes. Structure snapshots and call results receive separate instruction-owned slots after ordinary locals, and the complete frame is rounded to four bytes. Direct calls use `.rel.text` `R_386_PC32` relocations with addend `-4`; linked object and function addresses use `R_386_32` with addend zero. `MEMBER_ADDRESS` and `BIT_FIELD_LOAD` apply target layout after that relocation without changing symbol identity. Existing byte oracles retain the 61-byte VGA load function, 20-byte timer getter, 27-byte setter, 37-byte assignment chain, two 60-byte Paint functions, and 28-byte unsigned multiplication fixture. A separate division object contains exact signed and unsigned quotient and remainder functions. The signed functions use `CDQ` and `IDIV`, while the unsigned functions clear EDX and use `DIV`. They total 138 text bytes, five symbols, and no relocations. The comparison object covers signed and unsigned less-than and less-than-or-equal with `SETL`, `SETLE`, `SETB`, and `SETBE`. It contains the 127-byte active CupidASM helper and three 39-byte functions, for 244 text bytes and five symbols with no relocations. The combined object contains the exact 143-byte `cemit_power_of_two` function and the exact 127-byte `cfront_bool_valid` function. It totals 917 text bytes after call alignment. The decoder checks five logical AND branch targets and six branch targets in each logical OR helper, while all ten call-bearing relocations remain present at offsets 146, 197, 226, 286, 322, 378, 492, 543, 561, and 597. The shift object contains the exact 53-byte AES `rotw` helper and a 33-byte signed right-shift fixture. Its 86 text bytes cover `SHL`, unsigned `SHR`, signed `SAR`, and `OR`, with three symbols and no relocations. The CPUID-toggle object contains one exact 69-byte local function, two symbols including the null symbol, no relocations, and decoded `XOR` coverage. The memory-alignment object contains one exact 73-byte local function, two symbols including the null symbol, no relocations, and decoded `NOT` coverage. The integer-unary object contains four exact functions totaling 86 text bytes. It has five symbols, no relocations, and decoded `NEG`, `TEST`, `SETE`, and `MOVZX` coverage; unary plus emits no target instruction. The integer-cast object contains two exact functions totaling 52 text bytes, with sizes of 35 and 17 bytes. It has three symbols, no relocations, and decoded `NOT`, `ADD`, and `NEG` coverage; the casts emit no target instruction. The complete `dis_signed_bits` object contains one exact 143-byte local function and 71 decoded instructions. Its two branch targets are byte offsets 53 and 111. It has two symbols including the null symbol, no relocations, and repeats byte for byte. The complete `syscall_sleep_ms` object contains one exact 94-byte local function and 43 decoded instructions. Its false exit lands at byte offset 92, its backward jump lands at byte offset 20, and three direct-call relocations are at offsets 11, 24, and 80. The focused Doom tick-loop object contains one exact 125-byte local function and 59 decoded instructions. Its false exit lands at byte offset 123, its backward jump lands at byte offset 6, and its two direct-call relocations are at offsets 14 and 78 with addend `-4`. The combined loop object has 426 text bytes and ten symbols including the null symbol. It contains the 107-byte browser function plus eight loop-control functions totaling 319 bytes, with exact decoded branch targets and no relocations. The bit-field object adds three exact functions totaling 63 text bytes. It covers unsigned `SHR`, signed `SAR`, storage offsets 0, 4, and 8, and a full-width field that needs no shifts. Its three direct-object relocations are at offsets 4, 25, and 49 with addend zero. A separate bit-field mutation object contains 20 functions in 1,415 text bytes, 21 symbols including the null symbol, and no relocations. Its decoder and execution oracle cover all ten compound operators, signed and unsigned prefix or postfix wraparound, neighboring-bit preservation, volatile 32-bit direct stores, and single evaluation of a side-effecting indexed record designator. The exact 272-byte four-byte switch function adds six comparisons, six conditional branches, seven direct jumps, six returns, two symbols including the null symbol, and no relocations. A separate full-width switch object contains two 252-byte functions, 504 text bytes with fingerprint `DBC82148`, three symbols including the null symbol, and no relocations; its execution oracle covers signed and unsigned cases, one-word near misses, defaults, argument preservation, and stack discipline. The exact integer-mutation object has four functions of 35, 45, 78, and 43 bytes. Its 201 text bytes cover prefix, postfix, multiplication compound, right-shift compound, and file-object update sequences. It has six symbols, four decoded returns, one `R_386_32` relocation to a four-byte BSS object at text offset 162, and byte-identical repeated emission. A separate object-pointer contract has six functions in 198 exact text bytes for inequality, equality, unsigned order, and explicit integer/object-pointer casts. The pointer-condition contract has eight functions in 372 exact text bytes for logical not, short-circuit logic, conditional selection, and every supported statement condition. Both have no relocations, exact symbol spans, checked target bytes, shared-decoder coverage, and byte-identical repeat emission. The pointer-arithmetic object adds nineteen functions in 811 exact text bytes. It has twenty-one symbols, one sixteen-byte BSS array, two `R_386_32` relocations, complete-object strides of one, two, four, and twelve bytes, and decoded pointer addition, subtraction, difference, subscript, and mutation sequences. The function-pointer object adds thirteen functions in 513 text bytes, seventeen symbols, nine text relocations, and one data relocation. Its first 234 text bytes are exact, and the decoder finds four register-indirect calls, one direct call, and thirteen returns. The automatic-object proof adds five functions in 264 exact text bytes, nine symbols, and three direct-call relocations. It pins 16-byte and 8-byte aggregate frames, a 3-byte local at EBP minus 3, a mixed 12-byte frame with locals at EBP minus 3 and EBP minus 12, and a 12-byte `children` frame whose call relocation starts at offset 255. The narrow-integer object checks signed and unsigned byte and word loads, exact-width stores, all four AL or AX extension forms, full-word `_Bool` conversion, four direct calls, three register-indirect calls, 31 returns, and a two-byte BSS object aligned to two bytes. The narrow-mutation object adds eight functions in 878 exact text bytes, ten symbols, one byte of BSS aligned to one byte, and one absolute relocation. Shared decoding checks signed and unsigned byte and word loads, fourteen byte stores, four word stores, promoted arithmetic, and eight returns. Mixed data/function, arithmetic, unary, cast, selection, loop, switch, member, bit-field, assignment, mutation, and narrow-value objects repeat byte for byte. The cast-to-void object adds one 52-byte function, three symbols, one `R_386_PC32` relocation at offset 43 with addend `-4`, and byte-identical repeat emission. The structure-value object proof covers bytewise loads, stores, assignment results, direct and indirect calls, rounded arguments of three, eight, and twelve bytes, hidden-result returns, deterministic padding, direct-call relocations, and decoded `RET 4` epilogues. A separate call-alignment proof follows instruction-boundary control flow through direct, indirect, nested, branched, looped, scalar, and structure-call functions. It exercises padding of zero, four, eight, and twelve bytes, checks ESP at every reachable call, and symbolically verifies three preserved argument values. The GNU assembly object proofs repeat byte for byte, decode the active operand-bearing and operand-free CPU instructions, check EBX preservation where required, reject unsupported template text without publishing partial output, and recover in the same job. Bounded decimal long-double constants write exact twelve-byte snapshots and load them with `FLD m80`. Static scalar and aggregate fixtures pin exact positive, negative, signed-zero, and maximum bounded payloads, section placement, symbols, padding, deterministic repeat emission, malformed metadata rejection, and recovery. Floating truth compares `float` and `double` with SSE zero and automatic `long double` with x87 zero; parity handling makes NaN true, signed zeros false, and the x87 sequence stack-neutral. Runtime conversion between `long double` and every signed or unsigned i386 integer width uses `FILD` and truncate-mode `FISTP`, then restores the caller's x87 control word. The same integer-to-long-double sequence serves runtime arithmetic, all six comparisons, and conditional selection for every represented value integer or enum. Wide integer input to `float` or `double` uses the 64-bit `FILD` path and stores at binary32 or binary64 width. Mixed compound assignment uses the same conversion paths in either lvalue direction, including represented integer bit fields, before one exact-width store. The 74-function conversion object contains 13,549 text bytes with fingerprint `4FC4077B`, 75 symbols, and 135 relocations. Its decoder lock covers 42 binary32 loads, 44 binary64 loads, 35 signed 64-bit integer loads, 23 control-word saves, 24 restores, 11 unsigned correction branches, and the expected arithmetic operations. Thirty-three execution cases cover signed and unsigned endpoints, precision boundaries, every arithmetic operator and comparison predicate, both conditional directions, all mixed compound operators in both lvalue directions, assignment-result values, and one-time destination evaluation. Static conversion leaves reuse the exact integer and x87 data writers and emit no runtime work. Canonical x87 zero, subnormal, normal, infinity, and NaN payloads pass the frontend, Linear IR, and object boundaries. Binary32 and binary64 infinities keep their sign when widened, and every NaN uses the canonical quiet payload. Deferred automatic initializer forms, aggregate categories beyond the supported structure slice, Boolean mutation, narrow bit fields, atomic pointer access, decimal long-double subnormals and long-double decimal ratios beyond the bounded parser, other floating-to-wide conversions, atomic floating compound assignment, atomic and long-double increment or decrement, broader GNU assembly forms, complete translation-unit emission, integration with the private in-kernel compiler, and a native/Python-free self-hosting path remain open. ADR 0251 records exact static long-double ELF data. ADR 0253 records runtime conversions between `long double` and integers. ADR 0254 records the corresponding static initializer conversions. ADR 0255 records the folded static control and finite-width data proof. ADR 0256 records canonical x87 payloads and special-value conversion. ADR 0260 records static long-double arithmetic. ADR 0263 records hosted floating updates. ADR 0288 records runtime integer and long-double usual conversions. ADR 0289 records wide integer conversion and usual arithmetic with `float` and `double`. ADR 0293 records exact decimal `float` and `double` literals. ADR 0296 records mixed arithmetic compound assignment. |
| Hosted wide arithmetic object proof | Observed | Twenty-six functions produce 165 exact IR instructions. The original 83-instruction prefix keeps fingerprint `245E6D8F4F77588E`; later slices separately pin multiplication plus signed, unsigned, mixed, narrowed, and chained division/remainder. The combined pre-multiplication operation object has 3,156 text bytes with fingerprint `B52392EA`, 26 symbols including the null symbol, and no relocations. Separate exact objects prove multiplication in 1,103 text bytes and thirteen quotient/remainder loops in 4,775 text bytes. Decoder-driven i386 oracles cover carry, borrow, wrap, signed non-overflowing cases, unary identities, multiplication cross terms, quotient and remainder sign rules, conversions, chaining, ABI state, and fresh result snapshots. Full-body guards bind active preprocessor, assembler, frontend, and X25519 requirements without claiming that every guarded function is object-emitted. Malformed metadata and constrained output fail transactionally and recover in the same job. |
| Direct `goto` object proof | Observed | Five functions produce 237 exact text bytes. The 44-byte forward function branches to byte offsets 28 and 36. The 76-byte backward function branches to offsets 62 and 3. Two 38-byte functions enter labels inside terminal `if` and `while` statements, with targets at offsets 22 and 30. A 41-byte function enters a label above one four-byte automatic local at offset 11. The object has six symbols including the null symbol, no relocations, and byte-identical repeat emission. A cross-function label mutation fails transactionally. |
| Hosted `switch` object proof | Observed | The unchanged `cfront_public_storage` function produces 272 exact text bytes. The decoder finds six comparisons, six conditional branches, seven resolved direct jumps, and six returns. The object has two symbols including the null symbol, no relocations, and byte-identical repeat emission. A malformed case fails transactionally. |
| Hosted integer-mutation object proof | Observed | Four functions produce 201 exact text bytes. Their sizes are 35, 45, 78, and 43 bytes. The decoder finds three additions, two subtractions, one multiplication, one logical right shift, and four returns. A four-byte BSS object receives one `R_386_32` relocation at text offset 162. Repeated emission is byte-identical. Atomic mutation retains a stable transactional diagnostic. Pointer, wide integer, and represented four-byte bit-field mutation have separate proofs. |
| Hosted narrow integer value object proof | Observed | The contract covers 30 functions and 31 decoded returns. It checks signed and unsigned byte and word loads, byte and word stores, sign and zero extension from AL and AX, full-word `_Bool` conversion, four direct calls, three register-indirect calls, four-byte cdecl cleanup, and a two-byte BSS object aligned to two bytes. Repeat emission is byte-identical and preserves the frozen input and job arena. Narrow mutation has a separate object proof. |
| Hosted narrow integer mutation object proof | Observed | Eight functions produce 878 exact text bytes with sizes 446, 108, 44, 44, 60, 60, 57, and 59. The object has ten symbols, one byte of BSS aligned to one byte, and one `R_386_32` relocation with addend zero. Decoding finds signed and unsigned byte and word loads, fourteen byte stores, four word stores, one multiplication, one signed divide, two unsigned divides, one left shift, two right shifts, and eight returns. A decoder-driven execution oracle checks EAX, the stored lane, and poisoned argument-slot padding in twelve signed and unsigned prefix or postfix cases at zero and wrap boundaries. Repeat emission is byte-identical and preserves the frozen input and job arena. Boolean, atomic, and non-four-byte bit-field mutation keep stable diagnostics. Wide integer mutation has a separate proof. |
| Hosted ordinary narrow bit-field promotion | Observed | The frontend keeps a direct member reference only when a narrow `unsigned int` bit-field read promotes to signed `int`. Switch conditions, ordinary operators, and compound-assignment right operands share the rule. Linear IR checks the load chain, member identity, declared width, layout width, and target type before accepting the specialized same-rank conversion. Removing the reference proves that generic same-rank unsigned-to-signed promotion remains invalid. Three functions emit 127 exact text bytes with four symbols and no relocations. Eight decoder-driven executions check results, unchanged storage and arguments, canaries, and cdecl state. Four forged metadata cases fail transactionally and recover. Guards account for all nine ordinary color reads in `kernel/doom/src/i_video.cc`; two exact-profile compiles reproduce its 9,288-byte object and SHA-256 `d04e91844763391d4224d14aefce64ece02a95c9a99c604e9ef5b1392974dd20`. ADR 0152 records the boundary. |
| Static pointer-preserving address casts | Observed/Partial | Checked-seed CupidC treats an explicit cast between two non-atomic pointer types as a representation-preserving layer while it extracts a static string or linked binding address. `(char *)""` keeps the terminating byte, and `(int *)&target` keeps the binding and addend. A cast through an integer remains outside the static-address boundary. The frontend contract checks both positives and the integer-detour failure. The production path compiles unchanged `kernel/doom/doom_libc_stubs.cc` to 14,352 bytes with SHA-256 `8f667113c54fa0b0d27ce83d134242065ba5b9258324a809e11e72229752ff3b`. ADRs 0182 and 0183 record the capability and seed boundary; ADR 0184 records production ownership. |
| Block-static address initializers | Observed/Partial | A static initializer can retain the symbol identity of a block-static object and emit an `R_386_32` relocation to it. The object contract checks one block-static pointer initialized with the address of a neighboring block-static integer, exact local symbols, data bytes, relocation counts, and a runtime load through the pointer. File objects, strings, and block-static objects share the same checked address-kind boundary. Runtime offsets, integer detours, and unsupported object categories remain rejected. ADR 0196 records the capability. |
| Earlier static `const` integer values | Observed/Partial | While parsing a static initializer, CupidC can reuse the direct integer initializer of an earlier file-scope or block-static non-atomic `const` integer. Chained scalars, arrays, and nested structures retain their converted target bits. Mutable objects, automatic objects, atomics, indirect initializers, and non-integer objects do not become constant expressions. This intentional Cupid C extension is narrower than an ISO C integer constant expression and preserves the unchanged address tables in the object contract's `atomic_oracle_execute`, an idiom strict GCC and Clang already fold. ADR 0196 records the boundary. |
| Non-atomic `long double` transport, literals, arithmetic, comparison, calls, and static data | Observed/Partial | Non-atomic automatic `long double` objects use the twelve-byte i386 target layout and x87 80-bit memory operations. Bounded finite normal decimal `L` tokens round an exact ratio to a 64-bit explicit significand with ties to even. Frontend and IR keep that significand and the 16-bit x87 sign and exponent. Automatic emission writes three exact snapshot words before an 80-bit load. Linear IR supports conversion among `float`, `double`, and `long double`, unary plus and minus, addition, subtraction, multiplication, division, and all six comparisons. A comparison accepts matching long-double values or a mixed `float` or `double` operand, loads right then left, emits `FUCOMIP ST0, ST1`, discards the surviving x87 value, and returns a normalized `int` with C unordered behavior. Direct and indirect fixed, variadic, and unprototyped arguments occupy twelve cdecl bytes. Functions return through x87 `ST0`; callers spill direct or indirect results into a twelve-byte snapshot. `va_arg(long double)` copies twelve bytes and advances to the following four-byte slot. Static-duration scalars, fixed arrays, and complete records may contain non-atomic long-double leaves. A leaf accepts implicit zero, a represented integer constant expression, or a bounded decimal `L` literal with parentheses and unary signs. Static conversion covers `_Bool`, plain `char`, every signed and unsigned integer width, and an enum whose compatible integer type has the represented target layout. Integer destinations other than `_Bool` truncate toward zero before the range check; `_Bool` tests the original floating value. The shared fixture proves the order with `-0.5L`, which becomes one for `_Bool` and zero for an unsigned integer. An integer-valued zero keeps `ZERO` initializer metadata. Frozen IR requires a primitive base to use its canonical target size, signedness, and alignment. An enum, its unwrapped base, and its compatible type agree on size, signedness, integer, object, and completeness flags, as well as alignment. A `QUALIFIED` node copies the referenced alignment unless it introduces `_Atomic`. An atomic introduction at any layer raises alignment to at least the target atomic alignment. An `ALIGNED` node requires an explicit, nonzero power-of-two alignment and may lower the referenced alignment. Object emission writes the ten value bytes, clears the two padding bytes, and selects `.bss`, `.data`, or `.rodata` from the exact payload and qualifiers. Atomic leaves fail recursively without following pointers. Runtime arithmetic, all six comparisons, and conditional selection apply the usual arithmetic conversion from every represented value integer or enum to `long double`, with conversion confined to the selected conditional arm. Exact frontend, IR, object, and hosted-runtime contracts cover `1.0L`, the next represented value above one, the largest bounded literal, `-1.0L`, both signed zeros, scalar and aggregate placement, malformed metadata, deterministic repeat output, recovery, calls, comparisons, variadic movement, and runtime conversion to or from every signed and unsigned i386 integer width, plus exact static initializer conversion between those integer kinds and bounded finite `long double`. Canonical x87 zero, subnormal, normal, infinity, and NaN payloads pass the frontend, Linear IR, and object boundaries. Binary32 and binary64 infinities keep their sign when widened, and every NaN uses the canonical quiet payload. Static `+`, `-`, `*`, and `/` use an unsigned 128-bit target packer with nearest-even rounding, gradual underflow, canonical special results, and no runtime IR. An 80-value shared fixture checks direct quiet NaN operands on both sides of every operator, all twelve bytes of each result, deterministic emission, output limits, malformed payload rollback, and recovery. Decimal long-double subnormals and decimal ratios beyond the bounded parser remain open. ADRs 0196, 0199, 0229, 0251, 0253, 0254, 0255, 0256, 0260, and 0288 record this slice. |
| Hosted bit-field mutation object proof | Observed | Twenty functions produce 1,415 exact text bytes with 21 symbols including the null symbol and no relocations. Shared decoding checks every symbol span, complete text coverage, one bit-field store per function, two reads for a partial-field update, and one field read for a volatile 32-bit update. A decoder-driven i386 oracle executes all ten compound operators, signed and unsigned prefix or postfix wraparound, neighboring-bit preservation, full-width unsigned wraparound, cdecl stack restoration, unchanged arguments, and poisoned memory guards, plus exactly one index advance in `states[(*index)++].value++`. Repeated emission is byte-identical and preserves the frozen input. Character-sized, Boolean, atomic, compact packed, and partial volatile mutations keep focused diagnostics. |
| Hosted wide parameter, argument, and variadic proof | Observed | The declared-parameter fixture has nine functions for single and mixed eight-byte parameters, direct and indirect calls, conditional selection, a declared wide parameter before an ellipsis, and a cursor started after a final wide parameter. Its deterministic object has ten symbols, four `R_386_PC32` relocations, and one `R_386_32` relocation. The ADR 0075 fixtures add exact packed type slices for zero-argument, direct, indirect, unprototyped, and nested calls. Their deterministic object executes direct and indirect wide variadic calls, direct and indirect wide unprototyped calls, mixed four-byte and eight-byte reads, signed reads, and successive wide arguments. Relocated i386 oracles check values, low-word and high-word placement, cursor movement, sixteen-byte call alignment, preserved arguments, ESP, and EBP. Malformed slices, constrained storage, and constrained output fail transactionally and recover in the same job. |
| Hosted wide operation and conversion proof | Observed | Focused functions cover runtime left shift, signed and unsigned right shift, AND, OR, XOR, conversion in both directions, and byte extraction. A relocated i386 oracle runs every defined shift count from 0 through 63, cross-word bit patterns, every represented narrowing lane, signed and unsigned widening, and low-word, high-word, and zero Boolean cases. It checks ESP, EBP, callee-saved EBX, unchanged arguments, deterministic repeat output, output-limit rollback, and recovery. The complete unchanged little-endian helper bodies emit with three exact external call relocations. A wide shift count remains a transactional unsupported case. |
| Hosted wide comparison and condition proof | Observed | Twenty-four functions lower to 264 exact IR instructions with fingerprint `9EE1D330DE86EDBB`. Their deterministic object has 3,341 text bytes with fingerprint `16626CE1`, 25 symbols including the null symbol, and no relocations. A decoder-driven i386 oracle executes all six signed and unsigned comparisons, mixed signedness, high-word truth, short-circuit logical operators, conditional selection, `if`, `while`, `do`, and `for`. It covers equal-high low-word order and a signed comparison that depends on the overflow flag. The oracle checks ESP, EBP, EBX, ESI, EDI, and unchanged arguments. Malformed metadata and constrained output fail transactionally, and the same job recovers. Full-body guards and execution cases cover `pp_if_value_truth`, `pp_if_is_negative`, and `pp_if_signed_less`. |
| Host-runnable compiler | Observed/Partial | The native and static i386 `cupidc` drivers compile one C11 source to a deterministic ELF32 object with ordered include roots, definitions, forced inputs, GNU or freestanding mode, and commit-gated output. The checked Linux and Windows six-tool cohorts carry CupidC and bind the same source snapshot. The active seed row below records their exact lineage. Both compared stages compile the normal contract cohort. The host compiler builds only explicit native oracles and development commands. |
| Compile CupidC and the remaining toolchain | Required/Partial | The checked v2 manifests are paired exact six-tool trust units, and their plans include CupidBuild. Linux compares 22 C objects, startup, and six tools. Native Windows compares 23 C objects, three assembly objects, and six tools. Both proofs freeze the same 59-file source closure. The preceding generation's CupidDis certifies every generated C object and startup object before linking. Each final-stage CupidDis strictly certifies all six corresponding images and rejects an entry-corrupted CupidBuild copy. The active seed and convergence rows below distinguish candidate proof from promoted-seed self-consumption. Python-free coordination remains open. |
| GNU used entity metadata | Observed/Partial | Checked-seed CupidC accepts `used` and `__used__` on file-scope objects and functions. Compatible redeclarations merge the flag into the canonical entity. Linear IR and object emission validate that frozen metadata names a visible file-scope object or function with a valid type. The attribute adds no IR instruction and does not change represented ELF32 bytes because every definition is already emitted. Strict Clang builds and focused frontend, IR, and object selectors pass. The generated `kernel/cpu/ksyms_data.cc` source uses the exact checked `section(".ksyms"), used, aligned(4)` declaration. Its production wrapper compiles the packed little-endian word array into a deterministic data-only object. ADR 0116 records the capability, and ADR 0123 records the production transfer. |
| GNU call-next address capture | Observed/Partial | Checked-seed CupidC accepts the exact volatile `call 1f\n1: popl %0` form with one modifiable four-byte integer `=r` output. Linear IR validates live and unreachable metadata. The i386 emitter uses Cupid's x86 model for a zero-displacement `CALL` and immediate `POP r32`, with no relocation. The 54-byte object proof uses shared decoding and a relocated state oracle to check the captured address, balanced stack, caller return slot, and preserved callee-saved registers. `kernel/lang/as.cc` and `kernel/lang/cupidc.cc` compile twice under the complete kernel profile to byte-identical validated objects and now belong to the normal CupidC cohort. ADR 0118 records the language boundary, and ADR 0123 records the production transfer. |
| GNU platform compatibility | Required/Partial | Active tracked C has 218 GNU or Cupid assembly sites across 40 files: 209 use GNU basic or extended syntax, and nine use Cupid `asm {}` blocks. It also has 71 real `__attribute__` sites across 30 files, containing 97 individual attribute-name occurrences. Checked-seed CupidC carries the represented entity attributes, exact CPU statement forms, named operands, every represented `libm.cc` assembly effect, descriptor and segment forms, naked IPI entries, and the exact dglibc jump effect. The corrected `kernel/cpu/libm.cc` emits a deterministic 16,164-byte ELF32 relocatable object through the normal checked wrapper. General clobbers, other independent input constraints, WRMSR, arbitrary control-register forms, `asm goto`, operand modifiers, named matching constraints, other compiler-barrier forms, general file-scope assembly, and arbitrary naked bodies remain open. These are platform requirements, not source simplifications. |
| GNU named assembly operands | Observed/Partial | Checked-seed CupidC accepts `[identifier]` labels before GNU statement-assembly input and output constraints. It resolves `%[identifier]` to the packed numeric operand index before public metadata freezes, so Linear IR and the i386 emitter keep their existing representation. Labels share the numeric form's lvalue, register-object, atomic, type, and constraint checks, while `%%` remains escaped text. Contracts cover named RDRAND and SETC register outputs, named x87 memory operands, malformed and duplicate labels, unknown references, unsupported named matching constraints, invalid memory objects, and escaped percent text. The corrected `kernel/cpu/libm.cc` probe emits every statement and file-scope effect in the translation unit. Named matching constraints and operand modifiers remain open. ADR 0159 records the naming boundary. ADRs 0161 through 0165 record the five represented libm statements, ADR 0166 records the `fabs` effects, ADR 0169 records rounding, ADR 0171 records remainder, ADR 0172 records exponent/logarithm, ADR 0173 records the final cdecl bridges, ADR 0174 records seed carriage, ADR 0176 records production ownership, and ADR 0209 records the active correction. |
| GNU x87 double-power memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `libm_pow_impl()` statement with one modifiable, non-atomic `double` `=m` output, four addressable, non-atomic `double` `m` inputs, one `memory` clobber, and no other clobber. Linear IR evaluates all five addresses once in source order. The active source uses GNU `fsubr %st, %st(1)`, and Cupid's shared model emits canonical `FSUB ST(1), ST(0)` as `DC E9` for `x - round(x)`. The deterministic function has 116 text bytes, no relocations, maximum x87 depth three, and balanced depth on return. Frontend, IR, and object contracts cover the corrected and legacy spellings, wrong objects and widths, forged metadata, deterministic output, constrained output, rollback, and recovery. ADR 0161 records the original boundary, ADR 0174 records the first seed carriage, ADR 0176 records production ownership, ADR 0207 records the correction, ADR 0208 records seed carriage, and ADR 0209 records the active-source move. |
| GNU x87 mixed-width float-power memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `libm_powf_impl()` statement with one modifiable, non-atomic `float` `=m` output, two addressable, non-atomic `float` `m` inputs, two addressable, non-atomic `double` `m` inputs, one `memory` clobber, and no other clobber. Linear IR evaluates all five addresses once in source order. The emitter shares the seventeen-instruction power sequence while using 32-bit loads and store for the float values and 64-bit loads for the constants. The deterministic function has 116 text bytes, no relocations, maximum x87 depth three, and balanced depth on return. Contracts cover width-specific diagnostics, forged metadata, constrained output, determinism, rollback, unreachable validation, and recovery. Later represented file-scope effects complete `libm.cc`, which the checked production wrapper now owns. ADR 0162 records the boundary, ADR 0174 records seed carriage, ADR 0176 records production ownership, and ADR 0209 records the active corrected form. |
| GNU SSE2 square-root register operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `sqrtsd %1, %0` statement in `libm_sqrt_impl()` with one modifiable, non-atomic `double` `=x` output, one non-atomic `double` `x` input, and no clobbers. Linear IR evaluates the output address before the input value. The emitter uses XMM0 privately and asks Cupid's shared x86 model for the `MOVSD`, `SQRTSD XMM0, XMM0`, and final `MOVSD` store. The deterministic function has 65 text bytes and no relocations; the direct statement occupies 14 bytes. Contracts cover wrong widths and object kinds, forged metadata, constrained output, deterministic output, unreachable validation, rollback, and recovery. Later represented file-scope effects complete `libm.cc`, which the checked production wrapper now owns. General `x` constraints remain open. ADR 0163 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU x87 atan2 memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `libm_atan2_impl()` statement with one modifiable, non-atomic `double` `=m` output, two addressable, non-atomic `double` `m` inputs in `y`, `x` order, and one `memory` clobber. The named and normalized templates use the same checks. Linear IR evaluates all three addresses once in source order. The emitter asks Cupid's shared x86 model for the two loads, `FPATAN`, and final store. The deterministic function has 53 text bytes and no relocations; the direct statement occupies 15 bytes and leaves the x87 stack balanced. Contracts cover named operands, wrong types and object kinds, forged metadata, constrained output, deterministic output, unreachable validation, rollback, and recovery. Later represented file-scope effects complete `libm.cc`, which the checked production wrapper now owns. General x87 programs remain open. ADR 0164 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU x87 exponent memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `libm_exp_impl()` statement with one modifiable, non-atomic `double` `=m` output, two addressable, non-atomic `double` `m` inputs in `x`, `log2e` order, and one `memory` clobber. The named and normalized templates use the same checks. Linear IR evaluates all three addresses once in source order. The emitter asks Cupid's shared x86 model for the complete `exp2(x * log2(e))` pipeline. The deterministic function has 71 text bytes and no relocations; the direct statement occupies 33 bytes, reaches x87 depth three, and returns to its incoming depth. Contracts cover named operands, wrong types and object kinds, forged metadata, constrained output, deterministic output, rollback, and recovery. Later represented file-scope effects complete `libm.cc`, which the checked production wrapper now owns. General x87 programs remain open. ADR 0165 records the boundary, ADR 0174 records seed carriage, ADR 0176 records production ownership, and ADR 0209 records the active corrected form. |
| GNU fabs file-scope assembly | Observed/Partial | Checked-seed CupidC accepts the exact aligned `fabs` mask block followed by the `fabs` and `fabsf` wrappers. The mask effect reserves the first 32 bytes of `.rodata` at alignment 16 and defines local `STT_NOTYPE` symbols at offsets 0 and 16. It is placed before ordinary and block-static objects, and a mixed-data contract keeps a later constant at offset 32. `fabs` contains 15 text bytes and one `R_386_32` relocation at function offset 10 to `fabs_mask_d`. `fabsf` contains 14 bytes and one `R_386_32` relocation at function offset 9 to `fabs_mask_s`. Both use the shared x86 model. Contracts cover source order, prototypes, exact bytes, symbols, relocations, duplicates, missing masks, label conflicts, forged metadata, deterministic output, rollback, and recovery. Later represented families complete `libm.cc`, which the checked production wrapper now owns. ADR 0166 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU libm rounding file-scope assembly | Observed/Partial | Checked-seed CupidC accepts the exact `floor`, `floorf`, `ceil`, `ceilf`, `round`, `roundf`, `trunc`, and `truncf` definitions. Each wrapper saves the incoming x87 control word, clears the RC field with `0xf3ff`, selects `RC=01`, `RC=10`, `RC=00`, or `RC=11`, applies `FRNDINT`, restores the original word, and returns the source width through XMM0. The nearest-even pair omits the OR instruction. The family adds 384 text bytes with exact symbol offsets and no relocations; every wrapper reaches x87 depth one and balances ESP and x87 depth. The decoder checks every instruction and operand. Negative contracts reject an altered control mask and a float prototype on `floor`, then prove rollback and recovery. Later represented families complete `libm.cc`, which the checked production wrapper now owns. ADR 0169 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU libm remainder file-scope assembly | Observed/Partial | Checked-seed CupidC accepts the exact `fmod` and `fmodf` definitions with their two-argument scalar prototypes. Each function loads `y` below `x`, repeats `FPREM` while status-word C2 is set, and uses a rel8 `JNE` with displacement `-10` back to the reduction instruction. `FSTP ST(1)` discards the divisor before the width-specific result moves through XMM0. Each wrapper contains 35 text bytes, reaches x87 depth two, balances ESP and x87 depth, and has no relocation. The decoder checks all twelve instructions and their operands. Negative contracts reject an altered C2 mask and a float prototype on `fmod`, then prove rollback and recovery. This slice ended at the aligned constant block on line 544; the exponent/logarithm row records the later boundary. The production `libm.cc` root uses this path through the checked wrapper. ADR 0171 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU libm exponent/logarithm file-scope assembly | Observed/Partial | Checked-seed CupidC accepts the exact aligned `libm_log2e_const` and `libm_ln2_const` block followed by `exp2`, `exp2f`, `exp`, `expf`, `log2`, `log2f`, `log`, and `logf`. The block contributes 16 `.rodata` bytes at alignment eight and two local `STT_NOTYPE` symbols at offsets 0 and 8. The exponent pairs share the `FRNDINT`, `F2XM1`, and `FSCALE` sequence. The logarithm pairs use `FYL2X` with either one or `ln(2)` below the argument. The functions add 264 text bytes: 37 bytes for each base-two exponent, 45 for each natural exponent, 23 for each base-two logarithm, and 27 for each natural logarithm. `exp`, `expf`, `log`, and `logf` each carry one `R_386_32` relocation to the matching constant. Decoder contracts check every instruction and operand, maximum x87 depth three, balanced ESP and x87 state, data bytes, symbols, and relocations. Negative contracts cover changed data, missing, late, and duplicate blocks, label conflicts, a wrong prototype, forged metadata, output limits, rollback, and recovery. The following cdecl bridge row records the completed translation unit. The production `libm.cc` root uses this path through the checked wrapper. ADR 0172 records the boundary, ADR 0174 records seed carriage, and ADR 0176 records production ownership. |
| GNU libm cdecl bridge file-scope assembly | Observed/Partial | Checked-seed CupidC accepts the exact final 18 wrappers in `kernel/cpu/libm.cc`: binary `pow`, `hypot`, and `nextafter` pairs plus unary `asin`, `acos`, `sinh`, `cosh`, `tanh`, and `cbrt` pairs. It validates each public wrapper and matching external `libm_*_impl` prototype. Four shared float or double, unary or binary stack shapes copy the original cdecl words, issue a direct call, reclaim the words, store ST(0), and move the result into XMM0. The family has 558 text bytes, 18 global defined wrapper functions, 18 global undefined callee functions, and 18 `R_386_PC32` relocations with known addend `-4`. Decoder contracts check every instruction, displacement, width, call field, cleanup, result bridge, return, ESP balance, and x87 balance. Negative contracts cover changed templates, missing callees, wrapper and callee type mismatches, forged metadata, output limits, rollback, and same-job recovery. Two exact kernel-profile compiles of corrected `libm.cc` produce the same valid 16,164-byte object. General GAS remains open. The normal checked wrapper owns the root. ADR 0173 records the boundary, ADR 0174 records seed carriage, ADR 0176 records production ownership, and ADR 0209 records the active correction. |
| GNU dglibc jump file-scope assembly | Observed/Partial | Active `kernel/doom/dglibc.cc` uses the corrected pair. `dg_setjmp` is marked `returns_twice`, its 31-byte body records `ESP + 4`, and `dg_longjmp` is `noreturn` with the existing 38-byte body. Checked-seed CupidC validates both prototypes and emits both functions through Cupid's shared x86 model with no relocation. It also retains the historical 27-byte compatibility form for reproducibility. Decoder checks cover every save, restore, test, branch, move, return, and indirect jump. Negative cases cover changed text, mismatched declarations, missing control-flow metadata, constrained output, rollback, and recovery. The active 93,332-byte dglibc object has SHA-256 `e2496b01c93a7858a0c035b53aea0ad834d95d2be3f7ae49574d1759ebec34d6`. The guest self-test executes direct longjmp and exit landings. ADRs 0182 through 0184 record the historical frontier; ADR 0212 records the corrected compiler form, ADR 0213 its checked-seed carriage, and ADR 0214 active adoption. |
| GNU returns-twice direct calls | Observed/Partial | Checked-seed CupidC accepts `returns_twice` and `__returns_twice__` on file-scope function declarations and merges the property across compatible redeclarations. Marked functions must remain direct call targets; automatic and static conversions to function pointers fail. Supported calls use four-byte cdecl arguments and may return void or any nonaggregate type. The emitter uses the validated Linear IR depth to spill each live operand below the arguments into call-owned frame slots, restores those words after cleanup, and then publishes the call result. One multi-source traversal checks all marked-call continuations in linear time. A live-prefix site fails if the traversal can reach it, while a call with no live prefix may repeat. The base deterministic object covers a bare return, an initializer lvalue, arithmetic, and two branch-exclusive restart sites. It has 334 text bytes, fingerprint `FCE5B12C`, five call relocations, and exact spill and restore sequences. Separate fixtures cover declaration propagation, zero and multiple arguments, void, `long long`, and `double` results, no-live-prefix repetition, and 64 mutually exclusive branches. Negative cases cover live-prefix reentry, function-pointer conversion, aggregate, wide-integer, and `double` arguments, an aggregate result, output limits, rollback, and recovery. The checked-seed carriage object is 500 bytes with SHA-256 `992a554a6fe0d23cba3f33c0faedcf44004c635a75924e3c61847fd1d2540fb8`. A decoder oracle models both returns, while the guest self-test executes active dglibc through repeated shell-session landings. Outgoing-area arguments and aggregate results remain open. ADR 0212 records the boundary, ADR 0213 its seed promotion, and ADR 0214 its active use. |
| GNU legacy port alternative | Observed/Partial | Checked-seed CupidC retains the exact `Nd` input constraint used by the 8259 PIC and selects its valid DX alternative. The exact `outb %0, %1` and `inb %1, %0` templates require a 16-bit port, retain the 8-bit accumulator lane, and emit `EE` and `EC` through the shared x86 model. Focused frontend, Linear IR, and deterministic object contracts cover valid metadata, malformed spellings, bad types, fixed-register collisions, partial templates, rollback, and recovery. `kernel/cpu/pic.cc` compiles under the complete kernel profile and belongs to the normal CupidC cohort. Immediate-port selection remains open. ADR 0120 records the language boundary, and ADR 0123 records the production transfer. |
| GNU machine-state memory outputs | Observed/Partial | Checked-seed CupidC accepts exact volatile `fnstsw %0`, `fnstcw %0`, and `stmxcsr %0` templates with one `=m` output and no inputs or clobbers. The x87 status and control stores require a modifiable 16-bit integer; the MXCSR store requires a modifiable 32-bit integer. Linear IR evaluates one destination address per statement. The i386 emitter writes directly through that address and uses the shared x86 encoder, so no output staging slot is needed. Frontend, IR, and deterministic ELF32 selectors cover exact metadata, widths, instruction decoding, malformed frozen records, rollback, and recovery. The same compiler supports the later call-next statement in `kernel/core/panic.cc`; two complete profile compiles produce the same validated 10,212-byte object. The root now belongs to the normal CupidC cohort. ADR 0121 records the language boundary, and ADR 0123 records the production transfer. |
| GNU x87 and SIMD control-memory inputs | Observed/Partial | Checked-seed CupidC accepts exact volatile `ldmxcsr %0` with one addressable, non-atomic 32-bit integer `m` input and no outputs or clobbers. The same checked compiler accepts exact `fldcw %0` with the same shape and a 16-bit integer input. GNU semantics make a no-output assembly statement volatile even without that keyword. Linear IR evaluates each object address once, including indirect and unreachable forms. The i386 emitter loads the address into EAX and asks the shared x86 model for `0F AE 10` or `D9 /5`. Frontend, IR, and deterministic ELF32 selectors cover qualified objects, malformed source and frozen metadata, exact decoding, rollback, and same-job recovery. ADR 0146 records the LDMXCSR boundary, ADR 0253 records FLDCW, and ADR 0258 records seed carriage. |
| GNU MOVSS float memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile MOVSS round trip used by `fpu_boot_smoke()` and its one-way load and store forms. Each form requires the `xmm0` clobber. Outputs use a modifiable, non-atomic `float` lvalue through `=m`; inputs use an addressable, non-atomic `float` lvalue through `m`. Linear IR evaluates each address once in source order. The i386 emitter uses EAX and the shared x86 model for exact `F3 0F 10 00` loads and `F3 0F 11 00` stores. The deterministic 464-byte fixture has 79 text bytes, four symbols, and no relocations. Frontend, IR, and object selectors cover the three forms, malformed source and frozen metadata, constrained output, rollback, and recovery. `kernel/cpu/fpu.cc` passes all three forms and the exact x87 successor recorded below. The normal checked wrapper owns this production object. ADR 0148 records the MOVSS boundary. |
| GNU x87 sine memory operands | Observed/Partial | Checked-seed CupidC accepts the exact volatile `fldl %1`, `fsin`, `fstpl %0` block used by `stress_sin()`. It requires one modifiable, non-atomic `double` `=m` output, one addressable, non-atomic `double` `m` input, and no clobbers. Linear IR evaluates the output address before the input address, once each. The i386 emitter consumes those addresses through EAX and uses the shared x86 model for exact `DD 00`, `D9 FE`, and `DD 18` instructions. The deterministic 440-byte fixture has 70 text bytes, three symbols, and no relocations. Its bounded signed-zero oracle repeats the sequence sixteen times and checks balanced x87 depth without claiming general `FSIN` arithmetic. Frontend, IR, and object selectors cover malformed source and frozen metadata, constrained output, rollback, and recovery. Two complete compiles of `kernel/cpu/fpu.cc` produce the same validated 6,620-byte object with SHA-256 `14c3ea232b7d4455ceabd561c69293cc5849abae24d9f210aa69d64ed8c8a5cb`. The normal checked wrapper owns this production object. ADR 0150 records the boundary. |
| GNU descriptor-table and segment assembly | Observed/Partial | Checked-seed CupidC accepts the four exact volatile forms used by `kernel/smp/percpu.cc`. The LGDT forms require one addressable, non-atomic, complete six-byte `m` input and the exact `ax` plus `memory` clobbers. The standalone CS reload requires its `memory` clobber, while the GS form requires one represented 16-bit `r` input. Linear IR lowers a GDTR address or selector value once. The shared x86 emitter encodes LGDT, the AX immediate, and the DS, ES, SS, and GS moves. A relative `CALL`, `JMP`, and `RETF` trampoline reloads CS without an absolute local-label relocation. The deterministic 528-byte fixture has 117 text bytes, five symbols, and no relocations. Two complete compiles produce the same 6,760-byte object with SHA-256 `3c2c6f0e00e5edec1ca16cba91e9fc593d1c42e24f4ebd3591e5f574fb0dd772`. The normal checked wrapper owns this production object. ADR 0157 records the boundary. |
| Doom compatibility mode | Observed/Partial | The 83-file Doom and port cohort needs old or absent prototypes, five implicit calls, eleven function/data pointer conversions, compatibility headers, relaxed diagnostics, one explicit static string cast, and the exact dglibc jump block without weakening strict C mode. The driver expresses the audited `DOOM_TREE_I386` and `DOOM_COMPAT_I386` profiles. CupidC retains the sound driver's empty memory barrier, folds `am_map.cc`, selects one active union member for `info.cc`, and retains narrow bit-field provenance in `i_video.cc`. All 83 normal roots use `.cc` and compile through checked-seed CupidC. The wrapper fixes exact three-source and 80-source allowlists, freezes all 304 `.h` and `.inc` inputs, and rechecks the full source census before publishing validated objects. Missing or unlisted sources, input drift, links, and junctions fail closed. The object validator accepts the two `R_386_32` addends of 4 in `g_game.cc`; its active object is 52,004 bytes with SHA-256 `51aff2138ff2ee51bae9cc18e1dcc415567c6be1699ef0ef6f1ed2b009c30df1`. Repeated compatibility compiles produce 93,332-byte, 17,084-byte, and 10,352-byte objects. The four-CPU frontier includes the active nonlocal-exit lifecycle and asset-free filesystem checks. Earlier gates returned from two missing-IWAD launches. The fixed frontier now runs normal discovery, an explicit missing path, the shell-return marker, and a fresh CupidC-built `ls` on both NICs. Separate stateful frontier boots pass after swap keeps a FAT handle open. The official Freedoom 0.13.0 Phase 1 IWAD, license, credits, upstream checksum, detached signature, and provenance are pinned under `third_party/freedoom/0.13.0/`. Gameplay, game audio, game input, menu-driven save/load, and persistence across reboot remain open until that fixture passes the guest gates. ADRs 0182 through 0184 record the compiler frontier and transfer; ADRs 0211 and 0214 record the active storage and lifecycle corrections. |
| Doom dglibc and HomeFS bridge | Observed/Partial | One shared `errno` crosses Doom translation units. Checked stream modes, allocation and element-count arithmetic, append positioning, short I/O, static stream closure, `%f`, and bounded `fprintf` behavior run through dglibc. Known config and save names resolve beneath `/home/doom`; unrelated relative names and traversal fail. The active config loader is bounded and resets registered defaults between shell sessions. Config and game saves write a temporary stream and use native same-mount VFS rename without copy-and-unlink. HomeFS and RamFS reject busy unlink or replacement and keep live descriptors valid. HomeFS rejects malformed containers, duplicate mounts, and raw mutation of its reserved `HOMEFS.SYS` file. Its checked serializer enforces size arithmetic, names, duplicates, exact consumption, and a 32-level depth limit; nested write batches defer intermediate container rewrites and report the outermost publication result. The block cache returns writeback failures and stages failed reads away from live victims. FAT16 distinguishes missing files, I/O, and handle exhaustion; validates one-level 8.3 paths; rejects file/directory collisions; keeps live entries busy; and durably publishes replacement, deletion, and directory creation before old storage is released. The asset-free guest test covers production config helpers with test-only names, VFS copy and rename boundaries, cache read/write failures, RamFS limits, state-aware FAT handle exhaustion, FAT replacement and path rules, HomeFS ownership, batching, and depth. No fault-injected power-cut test or WAD-backed menu save/load and reboot proof exists yet. ADR 0211 records the boundary. |
| Artifact size regression and measured quality gate | Observed/Partial | `verify-artifact-sizes` is a direct prerequisite of `cupidos.img`. Make runs one `ARTIFACT_SIZE_CONTRACT` command with `--checked-manifest`. Its Python wrapper pins the raw policy, the paired v2 manifests, sixteen observations, and the exact six-image Windows seed directory. A `CUPSIZE2` request carries the Linux manifest digest, raw Windows manifest, and six regular-file size and digest observations. The C contract validates the Windows target, paired plan-manifest identity, parent lineage, exact inventory, producer roles, and observed bytes beside the policy and Linux manifest. On Windows, the wrapper materializes the captured PE seed, runs the native contract, checks an independent Python oracle, and rereads the cohort and pinned repository view before success. Membership, provenance, pairing, producer, or byte drift fails. The policy covers four OS artifacts, six Linux seed images, and six Windows seed images. CupidBuild is present on both hosts as a non-producer. A failure prevents image publication and preserves the existing image. Earlier fourteen-path results and image hashes remain checkpoint history. The broader 20 percent Cupid-to-oracle quality comparison remains open because no approved trusted cohort has a same-revision oracle. Capacity assertions remain separate safety checks. ADR 0267 records the regression policy, ADR 0297 records the contract transfer, ADR 0305 established the earlier fourteen-path closure, and ADR 0353 records the sixteen-path six-tool promotion. |
| FXSAVE pointer-input GNU assembly | Observed/Partial | Checked-seed CupidC represents the exact volatile `fxsave (%0)` statement with one independent four-byte object or `void` pointer `r` input and one `memory` clobber. Frontend, Linear IR, and object contracts cover source-order evaluation, unreachable validation, immutable metadata, malformed frozen units, rollback, and recovery. The shared x86 model emits exactly one `0F AE 00` FXSAVE at `[EAX]` in each fixture function. Full `KERNEL_I386` emission of `kernel/core/process.cc` produces two such instructions in a deterministic validated object. The normal graph builds that object through the checked wrapper. Broader FXSAVE templates and general clobbers remain open. ADR 0119 records the language boundary, and ADR 0123 records the production transfer. |
| GNU naked IPI wrappers | Observed/Partial | Checked-seed CupidC accepts `naked` and `__naked__` on a canonical file-scope `void (void)` function whose body contains one complete represented assembly statement. The wrapper form is exact `pushal`, a direct call to a declared C function, `popal`, and `iret`. The panic form is exact `cli`, `hlt`, and a backward relative jump. Linear IR permits no compiler-managed body or stack storage. The emitter omits the C frame and synthetic return, uses the shared x86 model, and publishes one `R_386_PC32` relocation for each wrapper call. Exact template, signature, placement, binding, frozen-metadata, constrained-output, rollback, and recovery checks pass. The earlier `.c` compiler-boundary object was 8,444 bytes with SHA-256 `806509a6dd1ac7eb34b7ffcb67a1f8852950663a274145584d0260da76dcba54`. The production `kernel/smp/smp.cc` object remains 8,444 bytes and has SHA-256 `bd3189b2a1a6d15728c559172f5d6acca0889103428085cec8cc1024742a22d1`; only the existing `__FILE__` spelling changes its bytes. The normal checked wrapper owns the object. ADR 0156 records the language boundary, and ADR 0167 records the production transfer. |
| Private whole-vector increment and decrement | Observed/Partial | Private JIT, AOT, and persistent REPL programs accept prefix and postfix `++` and `--` on modifiable whole `float4` and `double2` objects and fully indexed one-, two-, or three-dimensional array leaves. Automatic, global, block-static, and persistent REPL direct objects reserve the complete 16 bytes. Every update adds or subtracts an exact packed one. An indexed destination is evaluated once. Prefix returns the stored vector, while postfix returns the untouched old 128-bit payload, including NaN and negative-zero bits. Exact emitter bytes and execution contracts cover both vector widths, direct and indexed storage, every supported storage duration, JIT, AOT, REPL persistence, and same-state recovery. Const qualification is retained through typedef aliases. Const direct vectors, fixed-array leaves, and fixed parameters remain readable. Plain and arithmetic compound assignment, plus prefix and postfix `++` and `--`, receive focused modifiable-lvalue diagnostics before a store. Feature 14 requires `[feature14-update] PASS direct=6 leaves=3 once=6 payload=8`. SIMD pointers, record fields, rows, lanes, and computed rvalues remain outside this slice and receive focused errors. Fixed SIMD parameters and calls belong to the separate ADR 0299 boundary. This changes private compiler behavior without moving a build owner or adding a host dependency. ADR 0294 records the update boundary. |

ADRs 0067 through 0075 supersede the older wide limits in the broad ABI, IR, and object rows above. Declared eight-byte parameters, named arguments, ellipsis arguments, and unprototyped-call arguments use eight-byte cdecl slots. Every call carries a packed slice of its actual post-conversion types. Wide shifts, bitwise operations, addition, subtraction, multiplication, division, remainder, unary minus, and bitwise complement use private result snapshots; unary plus keeps its immutable input handle. Comparisons consume two snapshots and return a represented signed `int`; conditions test both words. Signed and unsigned switch dispatch duplicates the condition's snapshot handle and compares complete eight-byte case values. Compound assignment and prefix or postfix update reuse the same operation and snapshot paths after evaluating the destination once. A wide `va_arg` read also returns a private snapshot and advances the cursor by eight.

ADRs 0091, 0125, 0136, 0137, 0139, 0147, and 0199 supersede the older floating limits in the
broad frontend, ABI, IR, and object rows above. Explicit casts and assignment
conversion work between `float` and `double`. Matching floating conditional
arms keep their width; mixed arithmetic and conditional arms use `double`.
Source-head casts and assignment conversion accept every represented signed or
unsigned integer through 64 bits as input to either floating width. Runtime
arithmetic, all six comparisons, and conditional selection apply the same
usual arithmetic conversion. A conditional changes only the selected integer
arm and keeps the floating result type. Inputs through four bytes use SSE;
eight-byte inputs use x87 `FILD` with the unsigned correction when needed.
`+=`, `-=`, `*=`, and `/=` compute at the common width, convert back to the
left width, and evaluate the lvalue once. All six comparisons work for
matching or mixed widths. Static initializers also evaluate floating
arithmetic, comparisons, truth, logic, conditionals, and represented signed
or unsigned integer conversions through 64 bits without host floating
operations. Automatic `long double` now covers floating-width conversion,
unary plus and minus, all four arithmetic operators, twelve-byte direct and
indirect fixed, variadic, and unprototyped arguments, function returns, direct
and indirect call results, and `va_arg(long double)`. Static-duration scalars,
fixed arrays, and complete records may contain non-atomic long-double leaves.
Implicit initialization zeros the complete object. Explicit leaves accept
represented integer constant expressions or bounded decimal `L` literals with
parentheses and unary signs. Exact payloads and padding reach `.bss`, `.data`,
or `.rodata` under the ordinary static storage policy. Static conversion works
in both directions between bounded long-double values and every represented
integer kind. It keeps integer zero as `ZERO`. For destinations other than
`_Bool`, it truncates toward zero before the range check and accepts negative
fractions that truncate to unsigned zero. `_Bool` tests the original floating
value. Static long-double truth, comparisons, short-circuit logic, conditional
selection, and conversion to or from binary32 and binary64 fold into final
initializer records through the same target representation. Canonical x87
zero, subnormal, normal, infinity, and NaN payloads cross every frozen
boundary. Width conversion keeps infinity signs and uses one canonical quiet
NaN in either direction.
Static long-double `+`, `-`, `*`, and `/` fold through an unsigned 128-bit
target packer. The 80-result proof covers nearest-even rounding, gradual
underflow, finite limits, canonical special values, zero runtime IR, all
twelve object bytes, deterministic output, limits, rollback, and recovery.
Matching long-double operands and mixed `float` or `double` inputs support all
six comparisons through a balanced x87 register-stack sequence. Runtime truth
and `_Bool` conversion cover all three floating widths. Runtime casts,
assignments, arguments, and returns also convert `long double` to and from
signed or unsigned 8, 16, 32, and 64-bit integers. `FISTP` runs while the
emitter temporarily selects truncation, then restores the complete saved
control word. Unsigned 64-bit corrections temporarily use 64-bit x87
precision while retaining the caller's rounding mode. A twelve-control-word
runtime matrix covers every valid precision and rounding combination.
Runtime arithmetic, all six comparisons, and conditional selection apply the
usual arithmetic conversions between `long double` and every represented
value integer or enum. Conditional lowering converts only the selected arm.
ADR 0287 records the first `float` and `double` conditional boundary, ADR 0288
records the integer and long-double boundary, and ADR 0289 removes the
four-byte integer limit for `float` and `double`. ADR 0293 adds exact
source-head decimal literals through subnormal, underflow, and overflow
results. ADR 0349 adds exact C99 hexadecimal constants at all three floating
widths. ADR 0296 adds mixed arithmetic compound assignment in either lvalue
direction. Remaining gaps include decimal long-double subnormals and ratios beyond the bounded
parser, other floating-to-wide conversions, atomic floating compound
assignment, and atomic and long-double increment or decrement.
JPEG and glyph
rasterization exercise the represented production subset, while the checked
seed also emits the unchanged Doom automap object.

### Function code generation attributes in the checked seed

Checked-seed CupidC accepts `noinline`, `__noinline__`, `target`, and
`__target__` on file-scope functions. The supported target option is exactly
`general-regs-only`. Compatible declarations merge both facts into one
canonical binding. `noinline` preserves policy for a future inliner and has
no current byte effect. Each IR function retains the canonical code
generation mask. Linear IR rejects compiler-generated floating
instructions, values, and call arguments in a general-register-only
function. The emitter checks the mask and same frozen metadata before placement.
Explicit source assembly keeps its separate contract.

Frontend, IR, and object selectors cover both spellings, declaration order,
invalid options and placements, forged metadata, deterministic bytes,
rollback, and recovery. The checked seed also accepts the exact LDMXCSR
memory input at line 28, all three MOVSS float-memory forms in
`fpu_boot_smoke()`, the exact balanced x87 sine block in `stress_sin()`, and
the complete x87 round-down block in `str_floor()`.
`kernel/cpu/fpu.cc` now emits as a complete validated production object.
The extracted unchanged `str_floor()` helper also emits deterministically.
The checked seed carries the explicit double-to-`uint64_t` conversion, so complete
unchanged `kernel/core/string.cc` emits as a deterministic 14,460-byte object.
It also carries the exact
descriptor and segment forms, the Task 23 file-scope wrappers, and the naked
IPI definitions. The normal checked wrapper owns `fpu.cc`, `percpu.cc`,
`smp.cc`, and `string.cc`; their validated objects are 6,620, 6,760, 8,444,
and 14,460 bytes. ADRs 0141, 0146, 0148, 0150, 0156, and 0157 record the
language boundaries, ADR 0167 records the FPU and SMP transfer, and ADR 0181
records the string transfer.

Hosted CupidC now probes fixed frames larger than 4,096 bytes. Frames at or
below that boundary keep the existing one-step reservation. Larger frames use
steps no greater than 4,096 bytes and read the new page after every step,
including the final partial step. Naked functions and the zero-frame kernel
entry remain unchanged. Public object tests cover both sides of the boundary,
multi-page frames, output preservation, and same-command recovery. This is a
checked compiler capability. ADR 0275 records the prologue contract, ADR 0318
records the preceding linked-image seed, ADR 0353 records the paired v2
contract, and ADR 0367 records the preceding pair, and ADR 0370 records the preceding pair.

## CupidASM

| Capability | Status | Baseline evidence and gap |
| --- | --- | --- |
| In-OS JIT assembly and execution | Observed | The kernel `as` command now obtains its fixed image from the same `ctool_asm_assemble` operation as the hosted tool. A real `/demos/hello.asm` GUI-terminal smoke executed without panic, while the DEBUG boot self-test assembles `/demos/include_feature.asm` through VFS and checks the complete 631-definition runtime catalogue. Shell snapshots are region-aware so nested CupidC and CupidASM programs preserve their distinct fixed code/data regions. |
| In-OS AOT executable output | Observed | The shared assembler produces an ELF32 relocatable object with the caller-priority entry spelling. It promotes only that selected code label and leaves absolute bindings as relocations. In-kernel CupidLD links the object at text address `0x01A00000`; the adapter checks entry, layout, capacity, rollback, and recovery before publication. JIT still requests a fixed image. A private guest ran `as -o /hello-aot /demos/hello.asm` and `exec /hello-aot`. CupidASM produced a 15,680-byte `ET_REL` object, CupidLD linked an 8,536-byte ELF with two `PT_LOAD` segments, and PID 4 exited normally. The smoke passed in 79.661 seconds. ADR 0276 records the transfer. |
| In-OS raw and relocatable artifact output | Partial | One typed kernel request selects raw binary, unlinked ELF32 `ET_REL`, or the existing linked executable. Raw results retain their origin, source-derived code16, code32, and data ranges, and ordered source-resolved control edges. The adapter renders canonical `cupid.raw-map.v2`; validation rejects missing, duplicate, out-of-range, instruction-mismatched, wrong-target, and wrong-mode edges before publication. An unlinked result keeps undefined symbols and relocations without requiring an entry point. The shell exposes `-f bin|elf32|exec`, while the older AOT spellings continue to select `exec`. Raw image and map candidates plus matching linked v2 records are present before either target moves. Backups represent existing targets, and validated tombstones represent absent targets. The records advance to v3 after both public replacements, and either exact v3 record commits the pair. Recovery covers old/old, absent/absent, and mixed pending state, either surviving witness, and legacy v1 records. It restores a backup directly over its target, so a failed restore preserves the readable public file. The public request binds every private path to the normalized absolute target and fixed suffix. Focused kernel contracts cover exact v2 edges, mixed-mode bytes and data, external relocations, every command format, bad options, near-limit paths, repeated publication, standalone v1 recovery, marker order, overlapping transactions, corrupt records and tombstones, all publication phases, cleanup, rollback, and recovery. The combined hosted and kernel modules pass 41 tests. Checked-seed CupidC builds both changed kernel objects. The VFS still does not provide a durable two-file transaction or concurrent-writer lock, and a repeated guest exercise remains open. ADR 0337 records the kernel publication boundary, ADR 0348 records v2 edge retention and hosted linked recovery, and ADR 0379 records kernel protocol parity. |
| Intel-style x86 encoder | Observed | The shared frontend consumes the one typed x86 model for every instruction. The 32 active assembly inputs contain 1,520 instruction statements across 30 instruction-bearing files, 91 mnemonic families plus two active prefixes, 27 register names, and 223 true memory operands; the audit correction excludes quoted strings and bracketed directives. Strict Windows Clang, Linux GCC, and ASan/UBSan contracts assemble all 22 demos plus the five production sources across mixed 16/32-bit, segment/control, far, ModRM/SIB, x87, and SSE2 forms. |
| Labels, expressions, and relocations | Observed | Colon and dot-local labels, `equ`, `$`/`$$`, label differences, checked arithmetic, shifts, complement expressions, binary literals, deterministic branch relaxation, globals, externs, and absolute or PC-relative fixups are implemented. `global name:function` and `extern name:function` write `STT_FUNC`; declarations without the annotation remain `STT_NOTYPE`. Missing or unsupported type names fail transactionally with `CT6000018`. The real ISR and context-switch objects have semantic symbol and relocation parity, including `R_386_32` and `R_386_PC32`. All fourteen exported CupidBuild Windows startup symbols are now typed functions, and the active-source audit rejects an untyped startup export. Positive and useful failure contracts cover undefined, duplicate, overflow, layout, type, and relocation cases. ADR 0335 records explicit function typing, and ADR 0347 records the startup closure. |
| Directives and source composition | Observed | The active surface is implemented: eight `BITS`, three `ORG`, sections, globals/externs, `db/dw/dd/dq`, `times`, `equ`, `%define`, `%include`, `align POWER_OF_TWO[, FILL_BYTE]`, and all seven reserve spellings. Source head and the checked execution seeds let a raw source accept one `ORG` and one section identity. An `equ` preamble emits no section storage and does not claim implicit `.text`; the first section-bound statement or explicit section directive makes that claim. Repeating the selected section is valid, while a duplicate `ORG` or a different section reports an exact source diagnostic before output. ADR 0292 records fixed-point carriage of the corrected `equ` rule. Raw alignment uses the absolute `ORG` address. ELF32 alignment pads section offsets, raises `sh_addralign`, and leaves NOBITS padding out of the file. Fixed images align absolute region addresses, including unaligned caller-provided bases. Invalid boundaries, fill bytes, NOBITS fills, and overflow fail with focused diagnostics. Includes resolve from the including source parent and ordered logical roots with missing/cycle/depth diagnostics; the kernel orders those roots as shell CWD then `/`, yielding source parent, CWD, root lookup. No active source uses `%macro`; unrestricted macro support is not claimed. |
| Flat binary output for boot paths | Observed | CupidASM owns the production 2,560-byte boot image and 4,096-byte SMP trampoline, byte-identical to NASM with frozen SHA-256 evidence. Raw results publish source-derived code16, code32, and data ranges, their origin, and ordered control edges for direct relative transfers, immediate far transfers, and explicit indirect transfers. The CLI writes `cupid.raw-map.v2`; CupidDis accepts v1 for compatibility, while both production publishers require v2 with `--require-source-edges`. Active boot metadata contains nine local relative, two local far, and one external far row. SMP contains four local relative, one local far, and one indirect unprovable row. The combined checked seeds carry the format and policy. The normal rules invoke promoted CupidBuild directly with the source, Makefile, manifest, and all six seed images. CupidBuild owns locking, source and seed freezing, drift checks, private candidates, publication-boundary checks, and atomic publication, while each artifact keeps its image and map policy. The SMP operation requires CupidASM's private map to match the fixed 4 KiB AP startup policy, pins it through strict CupidDis inspection, and publishes only the binary. Missing, empty, malformed, different, changed, or source-edge-free maps preserve the previous output. Parent-replacement tests exposed a POSIX candidate leak when private work lived below the output parent. Windows now keeps a handle-pinned private directory below the stable repository root. POSIX uses one exclusive reservation plus flat candidate, map, stream, and frozen-input siblings opened through the pinned root descriptor. The transaction passes on Windows and Linux with Python unavailable. ADR 0277 records the first map format, ADR 0283 records the normal boot cutover, ADR 0308 records the SMP source-map handoff, ADR 0340 records source-resolved edges, ADR 0336 records the combined seed promotion, and ADR 0357 records direct publication ownership. |
| Deterministic ELF32 `ET_REL` output | Observed | CupidASM lowers sections, symbols, and fixups into the shared semantic ELF32 writer. The real ISR and context-switch sources match NASM's relevant section bytes, symbol bindings, and relocation semantics. Their 31 and two public entry labels now carry `STT_FUNC` without changing section bytes, offsets, bindings, or relocations. Their Make rules invoke the promoted CupidBuild seed directly. CupidBuild freezes the complete six-tool cohort, validates the private i386 relocatable and its executable bytes, runs CupidDis with strict decode, relocation ownership, local-target, and code-anchor policies, rechecks every transaction boundary, and publishes atomically. A function label in the middle of an instruction blocks publication and preserves the previous output. ADR 0286 records the publication gate, ADR 0335 records the typed symbol and relocatable-anchor capability, ADR 0336 records its seed carriage, and ADR 0354 records direct production ownership. |
| Assemble all active OS assembly | Observed | All five production sources and all 22 unchanged embedded demos assemble through the shared frontend. The normal Make graph attributes the five production transforms to CupidASM and none to NASM; every demo produces the same fixed image on two runs with implicit externs disabled, the exact required definition names and kinds, and deterministic test addresses. The `parity_gfx2d.asm` fixture supplies both `gfx2d_fullscreen_enter` and `gfx2d_fullscreen_exit`, matching the calls in the source and the exports in the kernel adapter. The adapter exercises the real 631-name case-insensitive catalogue, includes through VFS, JIT execution, and AOT execution. |
| Host-runnable assembler and self-build | Observed/Partial | `make -C toolchain all` publishes the static i386 Linux CupidASM built by the checked seed. CupidC emits the unchanged core, host adapter, and main source under the four-byte profile. The staged drivers build through stage four; stages two and three carry a possible codegen transition, and the convergence gate compares stages three and four. The current clean Linux proof matches 22 C objects, startup, and six tools with 36/7/42 failure/help/success groups. Checked CupidASM is the 505,148-byte active v2 image with SHA-256 `a461fd72b32a8da326a1aed044d7b7617df1fd40d6c074fe4c0c7218434ff945`. The clean native Windows proof matches 23 C objects, three assembly objects, and six tools with 24/7/29 groups. Earlier promoted-seed reproofs with 27/6/34 Linux and 16/6/21 Windows groups remain historical evidence; they are separate from the current clean proofs. `native-oracles` keeps a separate GCC or Clang build for comparison. |

Source-head native Windows reconstruction links CupidASM with the publication
startup and runtime objects and their exact four Kernel32 imports. The plan
contract rejects any loss of this raw-pair recovery closure.

## CupidDis

The active-object audit finds 461 existing object paths. Of those, 428 are
i386 ELF32 objects inside CupidDis's contract and 33 are native hosted COFF
objects outside it. CupidDis accepts all 428 ELF objects, including 41,977
`R_386_32` or `R_386_PC32` relocations and 15,182 local, global, or weak
symbols. The 240 normal CupidC-owned objects, checked tool images, user
objects and executables, ISR, and context-switch objects decode without a
true `db` fallback.

The last complete instruction-gap census predates ADR 0123. It found 4,164
logical instructions across 54 mnemonics in 108 host-compiled kernel and Doom
objects. Padding NOPs accounted for 2,551, packed integer SSE2 for 1,066, and
three-operand immediate `IMUL` for 391. Immediate multiply and both measured
compiler NOP slices are now represented. An independent boundary census found
1,100 ordinary multibyte NOP sites, occupying 6,610 bytes in 74 host-built
objects. It covers all measured lengths from `66 90` through the ten-byte
`66 2E 0F 1F 84 00 00 00 00 00` form. The same census found 568 exact Clang
forms with two through six leading `66` bytes and the fixed
`2E 0F 1F 84 00 00 00 00 00` tail. They occupy 7,380 bytes in 67 objects.
Across the historical set of 228 host-built i386 kernel objects,
CupidDis fallback rows fall from 6,952 in 77 objects to 1,901 in 36 objects,
with 1,781 rendered NOP rows. Packed-integer SSE2 is the next measured decoder
slice in that old corpus. A fresh source-head scan covers 377 active ELF
objects across the kernel, programs, drivers, Toolchain, and user build. All
377 decode without a read failure or true `db 0x` fallback row, including the
packed SSE2 instructions in the active SIMD object. No speculative decoder
form was added. Raw maps now classify ranges as code16, code32, or data. CupidDis sends
only code ranges to the x86 decoder, so tables and padding cannot consume
later code.

Checked-seed CupidObj also generates the exact packed kernel-symbol `.cc`
source from canonical CupidDis text. It validates line structure and i386
addresses, keeps nonprivate local, global, and weak text symbols, sorts by
address and input order, and keeps the first name for a shared address. Core,
CLI, fixed-point, and a real CupidASM to CupidDis to CupidObj contract cover
exact output, useful failures, arena and output rollback, and same-job
recovery. The current promoted Linux image is 397,068 bytes with SHA-256
`00064758399b61ea6425d7a4e685ef4b41bb7e566d39b550e30abe9a5cf78de8`.
The normal build now enters promoted CupidBuild, which preserves CupidDis's
exact text and gives it to this checked command. CupidBuild independently
renders the expected bytes and rejects output mismatch, lock contention, or
live input drift before atomic publication. ADR 0222
records the capability, ADR 0223 records its first seed carriage, and ADR 0224
records production ownership. ADRs 0243, 0280, and 0292 record preceding
carriage, ADR 0312 records the preceding trust unit, ADR 0318 records the
preceding linked-image seed, ADR 0323 records the preceding code-anchor seed,
ADR 0336 records the parent seed, ADR 0353 records the paired v2 contract, and
ADR 0367 records the preceding pair, ADR 0370 records the preceding pair, and ADR
0371 records direct production ownership.

| Capability | Status | Baseline evidence and gap |
| --- | --- | --- |
| In-OS instruction decoding | Observed/Partial | The kernel `dis`, `exec -d`, and CupidC JIT adapters use the same typed 16/32-bit x86 decoder and streaming formatter as hosted CupidDis. `dis_disassemble_raw` accepts fixed 16-bit code, fixed 32-bit code, or a borrowed ordered map of code16, code32, and data ranges. Its strict option rejects unknown, invalid, or truncated selected code before rendering, while the older `dis_disassemble` call remains permissive fixed-32 for current JIT callers. A native public-seam contract covers both modes, every range kind, a data-boundary label, strict and malformed-map failures, legacy fallback, and same-job recovery. Checked source and seeds read compatible `cupid.raw-map.v1` files and source-resolved `cupid.raw-map.v2` edges; typed validation rejects malformed, duplicate, out-of-range, instruction-mismatched, wrong-target, and wrong-mode rows, then supports rollback and recovery in the same job. The DEBUG self-test includes mixed-map success and strict failure beside the raw/JIT and temporary-file ELF paths. Active boot and SMP transactions require source-resolved v2 edges before publication. Source-head shell dis reads saved raw files with an explicit mode/base or a v1/v2 map through the shared parser; strict-known requests check before rendering. ADR 0473 and RAW-FILE-DISASSEMBLY.md record the saved-file interface and its qualification. The remaining bounded ADR 0005 instruction domain stays open. ADRs 0334 and 0340 record the source boundary, and ADR 0336 records seed carriage and production adoption. |
| Static i386 PE32 inspection | Observed/Partial | Source-head hosted CupidDis accepts CupidLD's deterministic static PE32 console profile. It reports PE and COFF headers, canonical sections, import libraries and named procedures, and shared-x86 disassembly for every executable section. Strict mode checks the entry and constant direct relative targets against decoded starts. All six checked Windows v2 seed images pass beside the independent Python validator, and a CupidLD fixture covers the import-free form. A separate Python parse reconstructs every rendered section, library, procedure, lookup cell, and IAT cell for exact report parity. Malformed headers, a memory-only span above the 2 GiB producer limit, overlapping or out-of-file sections, ordinal and malformed imports, unknown opcodes, invalid anchors and targets, rollback, output preservation, and post-allocation recovery have focused tests. Dynamic PE, base relocations, ordinal imports, PE symbols, and general layouts remain unsupported. The active paired v2 seeds carry this inspection support. ADR 0338 records the boundary, ADR 0353 records the paired v2 contract, and ADR 0367 records the preceding pair, and ADR 0370 records the preceding pair. |
| ELF32 executable inspection | Observed/Partial | The shared reader exposes checked static i386 `ET_EXEC` header and program-header views, including sectionless CupidC/CupidASM executables and sectioned CupidLD output. CupidDis selects executable `PT_LOAD` contents, preserves absolute symbols when sections exist, reports `PT_GNU_STACK`, and reports merge/string flags on inputs that truthfully retain them. Checked CupidDis explicitly validates `e_entry` and every defined `STT_FUNC` against decoded starts in file-backed executable code. It counts aliases separately and separates anchors outside code from anchors in the middle of an instruction. Both promoted seeds carry this code-anchor policy, and the normal publisher selects it for both linked kernel ELFs. CupidLD treats merge/string flags as input link semantics and clears them on final allocated output sections because its combined executable-section model has no single truthful entry size. Dynamic symbol tables/relocations are diagnosed as unsupported until the typed model represents multiple symbol-table domains. ADR 0320 records the source boundary, and ADR 0323 records carriage and production adoption. |
| ELF32 `ET_REL`, sections, symbols, and relocations | Observed | Hosted and in-process CupidDis reports serialized headers, sections, local, global, weak, undefined, TLS, and unnamed section symbols, and serialized-order relocations from the shared reader. It disassembles every executable `PROGBITS` section and overlays matching `R_386_32` and `R_386_PC32` fields without assigning relocation ownership to raw bytes. CupidDis counts code relocations that have no matching decoded four-byte field; the absolute and relative kinds must agree. The explicit local-target policy checks unrelocated direct targets, and the code-anchor policy requires each defined `STT_FUNC` to name a decoded start in executable `PROGBITS`. Each executable section owns one reusable instruction map for rendering, relocation ownership, anchors, and local-target setup. Relocation ownership keeps only the current instruction's bounded field state. Relocated operands stay outside the local-target count, while undefined functions and non-function symbols stay outside the anchor count. View-gated sorted indexes keep label traversal linear, make relocation lookup logarithmic, and never span caller callbacks. Positive and useful negative contracts cover the typed seam. CupidBuild applies the policy before publishing the ISR and context-switch objects. Both fixed-point drivers require known decode, local targets, and code anchors for every generated C object and startup object before linking. Fresh Linux and native Windows convergence pass with this policy, and the active v2 seeds carry it. ADRs 0335 and 0336 record the checked policy, ADR 0347 records fixed-point object certification, ADR 0350 records decode-map reuse, ADR 0353 records the paired v2 contract, and ADR 0367 records the preceding pair, and ADR 0370 records the preceding pair. |
| DWARF v4 source information | Missing | No line/debug information parser or source annotation is present. |
| Host-runnable object inspector | Observed/Partial | `make -C toolchain all` publishes the stage-four static i386 Linux CupidDis from the checked fixed point. Static ELF input defaults to all implemented views; explicit header, section, symbol, relocation, disassembly, and address-sorted GNU-`nm`-compatible modes are available. The normal root build runs the platform's checked execution seed for kernel symbol generation: native PE32 on Windows and static ELF on Linux. Host `nm` remains an optional oracle. The current pass-one output supplies a 130,506-byte logical blob with 5,161 selected text symbols through canonical CupidDis text. CupidDis reads the same shared symbols from the final kernel without address drift. Checked CupidObj generates the packed translation, and the checked CupidC wrapper compiles it. The four-vCPU GUI and in-OS CupidC smokes pass with both supported NICs. Raw input requires an explicit base and initial mode. Repeated `--range-at OFFSET:16|32|data` options classify later ranges in the same flat image, while `--mode-at OFFSET:16|32` remains a code-only alias. Buffered stdout failures are detected at flush and produce a processing failure. The stage-three and stage-four static inspector images match byte for byte and agree on raw decode, symbol listing, missing input, and malformed ELF behavior under WSL. The normal contracts also use checked CupidC and CupidLD; only host-built driver binaries and oracle contracts use a host compiler. Dynamic ELF and DWARF views remain open. |
| Encoder/decoder parity tests | Observed | One catalogue drives CupidASM and CupidDis plus both encoding directions. Checked manifests cover 189 active-ASM mode cases and 129 active-inline source-spelling/form rows; 159 additional focused/current-CupidC vectors exercise model boundaries. A fingerprint-bound contract now reaches all 604 catalogue rows. Its 1,202 encodable legal-mode witnesses pass the real encoder, both real decoders, and exact-form byte replay. It also locks 12 decode aliases, four invalid rows, two illegal-mode rejections, all declared row flags, and 2,641 proper prefixes under witness digest `8C570035`. A native CupidASM-to-CupidDis selector path checks exact bytes, strict known inspection, deterministic rendering, and canonical aliases. Active-source assembly still adds source-to-artifact parity over all 27 files, while focused negatives cover illegal prefixes, groups, registers, reserved PSRLW memory encoding, range failures, and transactional output. The exhaustive proof is by form and legal mode, not every operand-value combination. ADR 0298 records the boundary. |

Private CupidC supersedes the function-pointer limits in the mixed cdecl and
SIMD rows for a bounded set of uses. A named block-local
`T (*name)(parameters)` symbol retains its fixed signature. A file-scope
function-pointer typedef retains that signature when a free-function parameter,
Cupid class method parameter, declaration-initialized automatic object, or file
object uses the alias directly. Each automatic declarator receives a separate
signature copy. A typedef-backed file object may start as grouped zero,
`((void *)0)`, a compatible plain function designator, or its direct address,
receive a checked
plain assignment, clear to null, and make a typed indirect call. The typedef
table holds sixteen aliases, and each retained
signature holds at most 32 fixed parameters. Indirect calls use the direct
call's conversions and 4-, 8-, or 16-byte slots, including XMM0 SIMD results,
and reject arity or type mismatches with same-state recovery. Record-pointer
identity is retained; direct structure and array results reject. A
typedef-backed global callback may begin with a compatible defined or
later-defined function designator. The private JIT and fixed-address AOT paths
write or patch the initialized four-byte data slot before execution. Empty
`()`, alias chains, self-referential signature graphs, conditional initializers,
raw method parameters, callback-valued results, pointer-to-function-pointer
declarators with more than one `*`, and `void *` pointers remain outside this
retained path. A named raw callback file object and direct free-function
parameter retain the parsed result,
parameters, record identities, prototype state, and variadic boundary. A
retained raw signature also keeps callback-valued parameters recursively. Raw and
typedef-backed nested spellings compare by signature structure during
initialization, assignment, fixed-argument checks, conditionals, and function
declaration matching. Compatible uses keep the existing unprototyped callback
rule; declaration matching also requires the same prototype state. Nesting
stops after 16 callback signature levels. Each
callback value remains one four-byte i386 cdecl slot; the recursive graph is
type metadata only. Nested declarations share a 33-record backing pool with
outer raw declarations and active binding metadata. The built-in drawer
descriptor leaves 32 records for source declarations. Program and REPL
rollback restore their portion of that pool, the
typedef count, and side tables with emission, every
patch kind,
control state, definitions, prototypes, kernel bindings, and `__start` state.
Runtime initialization and assignment accept grouped function designators such
as `&(function)` and `&((function))`. ADR 0319 records direct explicit function
addresses. A structure or class field declared directly with a callback typedef
retains that signature for checked plain stores, null clearing, and copies into
named callback objects.
Nested record and indexed record-array paths keep the field metadata. Raw
callback field declarators retain the parsed signature. Direct postfix calls
through raw or typedef-backed fields use typed fixed and variadic cdecl
conversion, evaluate nested or indexed designators once, and preserve scalar,
floating, pointer, or SIMD results. Typedef-backed callback arrays on structure
and class fields retain the signature through indexed stores, named copies,
and direct calls, and evaluate the index once. One-dimensional raw callback
arrays at file scope, in block-static storage, and in persistent REPL storage
retain the parsed signature through indexed stores and calls. Fixed-size
automatic raw callback arrays use contiguous four-byte frame slots, are zeroed
on every declaration, and retain their signature through brace initialization,
indexed stores, copies, and calls. An explicit
unary `*` on the selected callback keeps that signature. An omitted bound is
inferred from a nonempty initializer, a fixed bound must be positive, and
unfilled fixed-array elements are zero. Initializers accept compatible or null
entries; later function definitions use the existing absolute data patch. The
same data-backed declaration path supports block-static raw callback scalars.

Unsized automatic, parameter, record or class field, and multidimensional raw
callback arrays remain open. Alias chains, conditional field values, raw method
parameters, aggregate results, callback-valued results, and self-referential
signature graphs also remain open. The
unchanged callback table in `kernel/doom/src/f_wipe.cc` is the active source
driver. ADR 0321
records typedef-backed field storage, ADR 0324 records grouped runtime
addresses, ADR 0325 records raw fields and direct field calls, and ADR 0328
records typedef-backed callback field arrays. ADR 0330 records data-backed raw
callback arrays, and ADR 0351 records fixed automatic storage. At the ADR 0328
checkpoint, the private callback ABI module
passed all 289 tests. At the ADR 0330 checkpoint, the module passed all 301
tests in 5.505 seconds. A
code-only AOT fixture emits one program header, keeps code at offset `0x80`, and
returns 17. The four-vCPU raw callback QEMU smoke passes with
`[feature14-callback-raw] PASS initialized=1 parameter=1 cleared=1 reassigned=1 calls=3`.
Its 32,981-byte log has SHA-256
`502152c8ae22fdb6b4a32159276de58c9368fa5c3a47a1803c2e0ca1da4873f7`.
The full GUI module passed all 126 tests in 0.333 seconds. The ADR 0330 private
frontier boot recorded all four CPUs online and
`[feature14-callback-raw-array] PASS modes=2 phases=3 calls=12 stored=1 persistent=1`
before the overall feature pass and clean JIT completion. The standalone
CupidC seeds do not contain this private parser. Checked-seed hosted CupidC
continues to own the production `f_wipe.cc` and `kernel/lang/cupidc.cc`
objects. The latter contains the unchanged `p_icon_set_drawer` declaration
that drives nested callback-parameter retention. Reviewed scalar bindings now
publish fixed signatures through the public registration seam, but
`p_icon_set_drawer` does not yet publish its nested child handle. ADR 0331
records recursive source signatures, and ADR 0332 records fixed native binding
publication. The checked seeds, object format, and host dependency set are
unchanged. At the ADR 0331 source head, the private ABI suite passes 310 tests
in 75.017 seconds and the GUI contract suite passes 128 tests in 0.955 seconds.
The private four-vCPU frontier records
`[feature14-callback-nested] PASS outer=1 inner=1 value=43`, the overall feature
pass, and clean JIT completion. Its 157,520-byte log has SHA-256
`b34a68aebdfecaeeb347c1ff4764cbe609a6ed2f154557a15133a601101585c6`.
The marker contract requires
`[feature14-callback-typedef] PASS float4=4 calls=1`,
`[feature14-callback-global] PASS float4=4 initialized=1 assigned=1`
`cleared=1 calls=2`, and
`[feature14-callback-automatic] PASS local=4 method=4 calls=2`, and
`[feature14-callback-field] PASS stored=1 copied=1 cleared=1 float4=4 calls=1`
in that order. Host tests prove the field marker contract. A focused four-vCPU
QEMU boot observes the field marker, `PASS feature14_simd`, and clean in-OS
CupidC JIT completion. Its 33,347-byte log has SHA-256
`14511351d544fe8c4d4293b64fbaa7de9a3fdcaeb69f2ac0553e9d0a71d29696`.
The
684.260-second poisoned-host build and 64.601-second private smoke are
preceding checkpoint history. The integrated build first reached the exact-size
gate with a 9,345,464-byte pass-one ELF, a 9,472,440-byte final ELF, and a
9,251,100-byte raw kernel. The artifact contract group passed all 46 tests in
4.160 seconds with four expected Windows skips. After those three policy rows
were updated, the repeated fully poisoned build passed in 874.531 seconds. It
checked all fourteen artifact-size paths, preserved the FAT contents, and staged
`test_iso/hello.iso`. Its final ELF, raw kernel, and image have SHA-256 values
`5810ddcb963cfadb4fea3b1343bb38c17ce3f762a48f25615b3feb653f1638e3`,
`4014b1b2acf34be4dd7483fb8aa9e8a8b0e76eea771c83669571cbf7b66fe0e3`,
and `31b25b6881419b1bb8a04b2b3765323b21c5706ac114af1a07b514dcdcd07ea3`.
The integrated strong private frontier uses e1000, four `max` vCPUs, SMP, a
private image, and the USB fixture. It passes in 883.513 seconds. The
framebuffer changes 89,630 pixels at 640x480. AC97 and the PC speaker produce
36,877,878 and 76,251 stereo 44,100 Hz frames with peaks of 25,600 and 29,912.
The direct-call, named-callback, typedef-callback, global-callback,
automatic-callback, and overall PASS markers each appear once and in order.
The feature run then prints a clean JIT completion. Its 161,418-byte log has
SHA-256
`bc30f5083b96a36362bec5975c0a88437c4f23515de329328bb03d8f6c3e9326`,
contains no rejection markers, and leaves the source image unchanged at
SHA-256
`31b25b6881419b1bb8a04b2b3765323b21c5706ac114af1a07b514dcdcd07ea3`.
ADR 0301 records named local callbacks, ADR 0303 records
typedef-backed free-function parameters and the AOT header correction, ADR 0306
records typedef-backed global storage and checked assignment, ADR 0310 records
automatic objects and Cupid class method parameters, and ADR 0313 records
static callback initialization.
The promoted standalone seeds do not contain this private parser or ELF writer,
so their reproof does not prove this capability.

Checked-seed raw inspection has an additional partial control-flow boundary.
With `--require-local-targets`, CupidDis marks instruction starts and checks
constant relative targets in a second decode pass. The report distinguishes
targets outside the image, in data, in code with the wrong mode, and inside an
instruction. Direct CALL, short and near JMP, and short and near Jcc forms are
covered. Active-source tests count nine bootloader targets and four SMP
trampoline targets. Separate Linux and Windows seed fixtures each prove one
local target; they do not replace the active-source counts. Production
CupidBuild selects the option for both transactions, and a failure preserves the
old output. Far and indirect targets remain outside the policy. A target that
lands on the wrong valid same-mode instruction cannot be distinguished without
source-label metadata. ADR 0300 records the source boundary, and ADR 0305
records carriage and adoption.

CupidDis applies the explicit policy to static ELF32 `ET_REL` input. It builds
one instruction-start map for each executable `PROGBITS` section and reuses it
for reporting, relocation ownership, and anchor checks. Local-target validation
adds only the target walk it needs. Unrelocated direct targets must remain in that
section and land on a start. Relocated operands stay outside the local count
and remain subject to executable relocation ownership. The report appends an
outside-section count. Typed and CLI contracts cover clean, relocated, outside-section,
mid-instruction, multiple-section, constrained-storage, fail-atomic, and
recovery cases. Both active CupidASM objects pass, and a changed context-switch
displacement fails. Both checked seeds carry this form. Production object
transactions select it with relocation ownership before publication. ADR 0309
records the source boundary, and ADR 0312 records carriage and adoption.

Checked CupidDis applies the same policy to static i386 ELF32 `ET_EXEC`
input. It builds one instruction-start map across nonoverlapping file-backed
executable load regions. Direct relative targets may cross regions, but they
must land on a recorded start. The report separates targets outside loaded
memory, in loaded memory without file-backed executable code, and inside an
instruction. Typed and CLI cases cover a second executable region,
non-executable data, an executable memory-only tail, overlapping regions,
constrained storage, and recovery. Typed and CLI negatives reject
`PT_DYNAMIC` and `PT_INTERP` inputs as outside the static certification domain.
Far and indirect transfers remain outside the policy. The normal kernel
transaction applies this rule to the frozen pass-one and final ELFs before
CupidObj flattening. ADR 0314 records the decoder boundary, and ADR 0318 records
seed carriage and production adoption. The generated audit reports failure,
help, and success counts of 27/6/34 for Linux and 16/6/21 for Windows. Generation
and checked comparison both pass. Both promoted-seed proofs include the same
linked local-target cases.

Checked CupidDis provides `--require-code-anchors` for static i386 ELF32
executables. With `--require-known`, it checks `e_entry` and every defined
`STT_FUNC` against the same decoded instruction starts used by the linked
local-target policy. Aliases count separately. Undefined and absolute
functions, along with non-function symbols, remain outside the count. The
report distinguishes anchors outside file-backed executable code from anchors
in the middle of an instruction. Typed, CLI, and fixed-point cases cover valid
aliases, both failure classes, excluded symbols, static-image requirements,
bounded storage, and recovery. The source-head behavior inventories are
27/6/34 on Linux and 16/6/21 on Windows. Both promoted seeds carry the option,
and the normal kernel publisher selects it for both linked ELFs. ADR 0320
records the source decision, ADR 0323 records preceding carriage, and ADR 0336
records preceding carriage and adoption. ADR 0367 records preceding carriage, and ADR 0370 records active carriage.

Checked-seed CupidDis attaches typed known, unknown, invalid, and truncated
instruction counts to an inspection report. Its `--require-known FILE
[FILE...]` policy checks every selected code region, keeps standard output
empty, and reports each failing path. Declared raw data and non-executable ELF
regions are excluded. Both active CupidASM `ET_REL` objects pass this policy
without losing their ordinary relocation render. Each object now passes the
policy as a private candidate before publication. The normal kernel path also
applies the policy to all 429 audited root object outputs plus the pass-one
and final kernel ELFs in the same transaction that performs flat extraction. A
9,076-byte LF-only manifest lists those
431 unique graph-ordered paths with SHA-256
`4f1936423ae06418fc2f75603c29a91997608fe82f48c323321523aed25a2ab0`.
Make keeps every path as a direct prerequisite. The first separate gate for
the preceding 429-path cohort froze
and rehashed the manifest and inputs around checked CupidDis. It passed in
185.526 seconds with exit 0 and empty streams. The current hostbuild
transaction freezes the selected seed manifest and five artifacts, the
431-entry manifest and cohort, and the existing `kernel.bin` boundary. Checked
CupidDis validates the private cohort before checked CupidObj flattens its
frozen final ELF. Hostbuild rechecks the live trust inputs and output before
parent-relative atomic publication. Every failure preserves the prior raw
kernel. At the first reviewed transaction checkpoint, the operation passed with
exit 0 in 187.054 seconds and published an
8,946,332-byte `kernel.bin` with SHA-256
`4f5f2591d01bcc4007773844e9bfb8112a16dd17fbd178014cc2056fefaab67d`.
The focused hostbuild suites each passed 31 tests on Windows and in WSL;
platform-specific cases were skipped on the opposite host. Moving private
flatten extraction onto the shared pinned-path helper remains deferred
maintenance. ADR 0266's immutable first-opcode index
preserves exhaustive decode selection while making the checked 128 KiB
throughput contract pass within 30 seconds. ADR 0262 records the source
boundary, ADR 0266 records indexed decoding, and ADR 0265 records seed
carriage and production adoption.

Source head and the checked seeds expose total and unmatched executable relocation counts for ELF32
relocatable inputs. A code relocation must begin at a compatible decoded
field in the same section, and one field can claim only one relocation. The
strict command rejects a mismatch even when all bytes decode. Three code
relocations and one excluded data relocation form the positive contract;
wrong-site and wrong-kind objects form the negative cases. Both checked seeds
carry the capability, and the fixed-point behavior matrix keeps an unmatched
relocation as a required failure. ADR 0290 records the capability, and ADR
0291 records production adoption.

The earlier audit checkpoint recorded 452 transforms across the three supported
roots and 443 under root `all`. Its tool participation totals are Python 258,
CupidC 250, CupidObj 192, CupidASM nine, CupidLD nine, CupidDis nine, and
CupidBuild 194. Four
transforms ran Cupid-built semantic contracts. It retained the 27/6/34 Linux
and 16/6/21 Windows fixed-point matrices. That audit generated in about 115 seconds,
and deterministic check mode passed in 122.30 seconds.

A poisoned-host normal `make -j2` passed in 1,057.969 seconds with all eleven
host code-generation variables pointed at invalid commands. That historical
build ran the separate strict gate before CupidObj flattened the kernel. The resulting `boot.bin`, pass-one
ELF, final ELF, raw kernel, and disk image have SHA-256 values
`46cc9778da2b5cc5e8f04d7cc4b07243c3e07d466626ad84fb813dc6fef3a0d3`,
`b21fa8954499a7857ee4b12fa3950fcc08ff3c6a6234c8ae72effc38c51fdc6d`,
`a0b57cd886369762b65d657bb3f2915ada8f30b52102535add89466eaf4f5976`,
`4f5f2591d01bcc4007773844e9bfb8112a16dd17fbd178014cc2056fefaab67d`, and
`4548005bd0aa1a3cffb74620c2309d53c6b291ea2505ed187034bf6b13f1bb37`.
Definitive four-vCPU E1000 and RTL8139 boot frontiers passed from that image
with exits 0 in 794.034 and 758.667 seconds. Both passed SMP, frontier,
framebuffer, AC97, and PC speaker checks without changing the source image.

The next 2026-08-13 poisoned-host checkpoint completed through the checked
native Windows execution seed. Its first invocation stopped at the 602.5-second
command limit; the resumed build finished in 968.5 seconds, for 1,571.0 seconds
of cumulative work. These artifacts superseded the earlier identities above
when this checkpoint was recorded:
the 2,560-byte `boot.bin` has SHA-256
`46cc9778da2b5cc5e8f04d7cc4b07243c3e07d466626ad84fb813dc6fef3a0d3`,
the 9,056,612-byte pass-one ELF has SHA-256
`e2f63b5cd9c4e2769b9d6bc893ab5cf778951b97aec954ece6cbac0cc429e92a`,
the 9,179,492-byte final ELF has SHA-256
`1bc06263dbf9849e6d2c594b6fb4be2a3f3b673c91f69d23a2d2e639b1f64776`,
and the 8,962,776-byte raw kernel has SHA-256
`3170aa71eafa656b1f6e23c918f1f472860f513c9c5cd0376d7d4f5f8a7d891c`.
The exact-size prerequisite accepted all nine artifacts before publishing the
209,715,200-byte image with SHA-256
`3b5dd6523a90d6ed0543a6ab2464892f3289b876654f9869f88db0901940b91e`.
A four-vCPU RTL8139 frontier passed from this image in 820.7 seconds. Private
CupidC emitted both feature-13 derived-update markers, compiled and loaded the
dedicated external ELF as PID 4, and reported that same PID exiting. The full
SMP, framebuffer, audio, USB detach/replug, and survival checks passed. The
completed dual-NIC checkpoint immediately before this
rebuild used image SHA-256
`326844ca58c1f864a6b9a2480dfaeb5ed71ec3df22cdb46da17a6bb356e7e726`.

The guarded 2026-08-14 production checkpoint includes in-kernel CupidLD and
the guarded normal boot edge. A poisoned-host normal build passed in 674.693 seconds
after CupidDis accepted all 431 production inputs. The pass-one ELF is
9,211,340 bytes with SHA-256
`2a6f5deafb580b30254483179d6dade9ed4ed7b17b39f9368137b1ff14932263`.
The final ELF is 9,334,220 bytes with SHA-256
`bc855462c1f8f42e34d94a974443f7c6e565d60b1913e3b6f33b3e6e375f3ed6`,
and the 9,114,084-byte raw kernel has SHA-256
`8b5d73e74538ce11c1fb074f88b3852d690038aa5cb3a8de3ce222e9df88cade`.
The resulting 209,715,200-byte image has SHA-256
`813c9b0c78f795c1ac9fcff59b9c4111a958a07eb1e3943dc7af60c536521110`.
The boot image is unchanged. A private four-vCPU QEMU boot reached JIT
completion in 49.257 seconds.

## 2026-08-14 integrated checkpoint

An earlier checked build passed with the combined compiler, assembler,
disassembler, ownership, and publication changes. Its kernel artifacts
were 9,219,620 bytes for pass one, 9,342,500 bytes for the final ELF, and
9,125,104 bytes for the raw image. A poisoned-host build published them in
625.8 seconds. Private guests completed both the CupidC `/bin/ls.cc` path and
the CupidASM `/demos/hello.asm` path. The checked Linux and Windows seeds carry
wide integer floating conversion, executable relocation ownership, and the
corrected raw `EQU` behavior.

## Shared object, linker, and bootstrap capabilities

The following seed evidence belongs to the preceding `9d2529a7` checkpoint.

The clean candidates from revision
`9d2529a718672edcd970f24960535db6ddbde5e4` matched 22 C objects,
startup, and six Linux tools with 36/7/42 failure/help/success groups, plus
23 C objects, three assembly objects, and six Windows tools with 24/7/29.
Both reports bind the 59-input snapshot
`bb4f598b2f72140d82d01fbfdedc14e4c774965d08c155ca848596daf3aa054f`.
The Windows plan is
`98e09aab876a9fa37ec07c38a0a57a014549a14c0ab10c740b3f80ede9d65669`.
The stage-four images are the active paired seeds. ADR 0393 records their
promotion and the 157 kernel recipe handoff. Earlier reconstruction failures
remain recorded under their dated checkpoints.

Checked-seed CupidObj provides transactional `wrap-jpeg` validation before its
ordinary binary wrapper. It accepts sequential SOF0 or SOF1 input, checks the
frame, scan, entropy marker handling, and terminal EOI, and preserves the
exact bytes. Three positive shapes, the active repository asset, and 21 useful
rejections match the retained Python validator. The normal recipe now runs the
promoted typed CupidBuild transaction, which applies its independent native
parser and controls guarded publication. ADR 0231 records the capability, ADR
0234 records seed carriage, ADR 0235 records the first production transfer,
and ADR 0368 records direct CupidBuild ownership.

Checked-seed CupidObj emits the pristine disk template through the empty FAT16
root directory. Compact and active layouts match the Python author byte for
byte, and both implementations escape a repeated FAT-size state by trying the
next cluster size. The command covers invalid geometry, kernel overlap, output
limits, rollback, and recovery.

The normal Make image path passes the checked seed manifest to
`tools/hostbuild.py image`. Hostbuild freezes the bootloader, kernel, stage
inputs, seed, and live output before checked CupidObj authors the private
template. Python builds the same template independently and requires exact
byte parity. It then preserves an existing FAT filesystem when valid, stages
the frozen files, extends the candidate to the requested image size, and
rechecks the seed, every present or missing input, and the live output. It
publishes under a cross-process lock with atomic replacement. ADR 0236 records
the capability, ADR 0237 records seed carriage, and ADR 0238 records production
ownership.

Checked-seed CupidObj builds the complete deterministic ISO fixture from
an ASCII manifest and typed logical inventory. It reproduces the tracked
61,440-byte ECMA-119 and `RRIP_1991A` image exactly. Core and hosted contracts
cover ordering, both path tables, directory block boundaries, forward `CE`
placement, absent `ST` fields, malformed inventories, storage limits,
rollback, and recovery. The normal recipe runs that checked operation first,
then accepts its bytes only after an independent Python render agrees. ADR
0239 records the source capability, ADR 0240 records seed carriage, and ADR
0241 records production ownership.

Checked-seed CupidObj also accepts `profile-manifest`. One bounded `CUPROF1`
snapshot carries profile membership and the raw bytes of each captured input.
CupidObj validates portable identities, hashes the bytes with its freestanding
SHA-256 implementation, sorts the logical sets, and emits the current
72,950-byte Doom profile JSON exactly. The complete 512-input and
2,048-membership boundary, SHA padding and repeated-block cases, useful
diagnostics, rollback, and same-job recovery have hosted and freestanding
coverage. The ADR 0243 5/15/13 carriage proof passed with host code generators
poisoned, and the current checked seed still carries the command. The normal recipe calls CupidBuild, which derives the frozen
snapshot, runs CupidObj first, and checks an independent native JSON render.
Seed, live-input, candidate, output, parent, and lock checks guard publication.
Identical bytes retain their timestamp; changed bytes publish atomically.
ADR 0242 records source authoring, ADR 0243 records its first carriage,
ADR 0244 records the first production publisher, and ADR 0383 records direct
ownership.

Checked-seed CupidLD publishes every CLI image through an adjacent candidate
created with exclusive-create semantics. It writes and closes the candidate,
reopens the file, checks its size and contents, and closes the verification
read before one replacement call. The fault harness preserves a sentinel
destination across partial-write, close, verification, and replacement errors,
then proves same-process recovery. On POSIX, CupidLD requests mode `0777`; the
process umask may remove any permission bits. The source audit requires the PE
dispatch to reach this publisher. The directory must remain stable under the
caller's control because the standalone CLI does not lock or pin the path.

The following seed evidence belongs to the preceding `9d2529a7` checkpoint.

| Capability | Status | Baseline evidence and gap |
| --- | --- | --- |
| Platform-neutral job, arena, buffer, path, source, and diagnostics core | Observed/Partial | One freestanding implementation passes hosted public-contract tests and compiles into the i386 kernel through real libc and heap/VFS adapters. DEBUG boot self-tests exercise checked invocation, allocation/path/output behavior, VFS commit/cleanup, missing-input translation, and real CupidASM include resolution. Hosted and kernel CupidDis/CupidASM, hosted CupidObj/CupidLD, and hosted CupidC preprocessing, declaration, type/layout, IR, and object operations consume the job interface. Their published arrays and diagnostics remain valid across transactional scratch rewind. The production kernel CupidC frontend has not migrated to these seams. |
| Shared ELF32 object library | Observed/Partial | One freestanding two-operation module writes deterministic i386 `ET_REL` objects and reads bounded typed static `ET_REL`/`ET_EXEC` views. Public contracts cover named/unnamed sections, byte-aligned and zero-count tables, symbols, weak/common storage, alignments, program headers, sectionless executables, both required relocations, explicit/implicit addends, determinism, rollback, malformed input, and an explicit unsupported diagnostic for dynamic symbol tables; GNU `readelf`, LLVM `ld.lld`, Clang, and the real NASM ISR object passed interoperability oracles. Kernel round-trip, CupidDis, CupidObj, and CupidLD exercise the same typed reader/writer seam. Multiple/dynamic symbol-table domains remain. |
| CupidLD | Observed | One freestanding transactional operation links ordered static i386 `ET_REL` inputs using either the exact `link.ld` subset or a fixed-text profile. It owns strong, weak, common, and script symbols; `R_386_32` and `R_386_PC32`; allocated-section selection; BSS; five permission-separated `PT_LOAD` segments; `PT_GNU_STACK`; symbol and string tables; assertions; and checked rollback. Compatible unrelocated merge atoms intern in stable first-occurrence order, while any atom overlapped by a relocation stays distinct. COMMON storage aligns from its absolute output address, and unsupported allocated section types or INIT_ARRAY/FINI_ARRAY/TLS/EXCLUDE semantics fail explicitly. The checked CLI owns both kernel passes and three user executables; all 425 pass-one and 426 final objects link with host-oracle section, segment, and symbol-set parity. Checked user links pass their frozen six-tool capture to the shared runner, whose post-run check rejects live cohort drift. Stage-three CupidLD links all six stage-four tools, and both converged stages link the contract cohort. The final linker images match and agree on fixed-address and production-script output plus preserved malformed-input failure under WSL. GCC or Clang builds only the optional native CLI and oracle contract. |
| CupidLD fixed-layout PE32 serialization and imports | Observed/Partial | Checked-seed CupidLD accepts `-m i386pe` for ordered static i386 ELF32 objects. It emits a deterministic PE32 console image at base `0x00400000`, with `.text` at RVA `0x1000` and each nonempty later category on the next `0x1000` boundary. Empty output categories are omitted. The image reserves and commits a one MiB stack; its heap reserves one MiB and commits 4 KiB. Repeatable import options produce canonical descriptors, lookup tables, IAT cells, strings, and directories 1 and 12 in writable `.idata`. The image has no base relocations, and writable executable input is rejected. Imported slots require a known, zero-addend absolute relocation; a direct call fails transactionally. An independent parser checks the fixed headers, stack and heap fields, and both the import-free and imported layouts. Both rebuilt stages produce matching Windows startup objects, CupidC objects, and images. Windows runs the validated image, requires its exact stdout marker and exit 37, and records the loader result separately. The checked Linux v2 seed matrix is 27/6/34. The audit records `cupidld.pe32_fixed_image`, `cupidld.pe32_imports`, and `cupid.windows_runtime_probe` without adding a production owner. The promoted seed carries these commands and the Windows loader proof. ADRs 0247 and 0248 record the original boundary, ADR 0258 records the preceding seed, ADR 0265 records its carriage, ADR 0274 records the stack policy, ADR 0312 records the preceding local-target seed, ADR 0318 records the preceding linked-image seed, ADR 0323 records the preceding code-anchor seed, ADR 0336 records the parent seed, ADR 0353 records the paired v2 contract, and ADR 0367 records the preceding promotion, and ADR 0370 records the preceding promotion. |
| CupidBuild typed JPEG publication | Observed | `cupidbuild embed-jpeg` owns one guarded publication transaction for a repository-relative JPEG and output object. It requires a six-tool v2 seed, freezes all eight inputs, runs frozen CupidObj `wrap-jpeg` under the original logical identity, and requires a data-only i386 `ET_REL` with the exact `.data` payload and three identity symbols. It then checks the frozen asset with an independent native sequential-JPEG parser. The validator accepts SOF0, SOF1, stuffing, and restart markers and has exact contracts for 21 malformed or unsupported classes. Source, seed, candidate, lock, destination, and output-parent drift preserve the previous object. Both fixed-point matrices compare the operation across consecutive CupidBuild images and prove progressive-input rollback. The promoted seeds carry the interface, and normal Make invokes it directly for both JPEG suffixes. ADR 0364 records the boundary, ADR 0367 records preceding seed carriage, and ADR 0370 records active carriage, and ADR 0368 records production ownership. |
| CupidBuild typed kernel-symbol publication | Observed | Promoted `cupidbuild generate-ksyms` freezes the pass-one ELF and six-tool cohort, captures bounded CupidDis `-n` output in the guarded transaction, and gives those exact rows to CupidObj `ksyms-source`. A separate native parser and renderer checks symbol classes, i386 addresses, stable address order, repeated-address selection, KSYM layout, word packing, and exact generated-source bytes. Malformed input, parity failure, drift, or lock contention preserves the previous destination. Linux and native Windows fixed-point matrices include successful generation and malformed-ELF rollback at 28/6/35 and 17/6/22. Both active seeds carry the operation, and the normal Make edge invokes the platform CupidBuild seed directly with the manifest and complete six-image closure. ADR 0369 records the source boundary, ADR 0370 records paired carriage, and ADR 0371 records production ownership. |
| CupidBuild typed Doom profile publication | Production-owned | Promoted `cupidbuild generate-profile-manifest` discovers the exact 83-source Doom cohort and 304 `.h` and `.inc` inputs, freezes that closure with the six-tool seed, builds `CUPROF1` from frozen bytes, and runs frozen CupidObj before rendering the canonical JSON independently. Byte parity and final membership, input, seed, candidate, output, parent, and lock checks guard atomic publication. Equal bytes preserve the existing timestamp. Windows may create the fixed `build` and `build/bootstrap` parents with parent-relative `NtCreateFile` and rolls back only empty directories whose returned handles it owns. POSIX requires both parents to exist because `mkdirat` followed by `openat` cannot safely prove creation ownership. Discovery retains every directory binding. Two full validation passes compare POSIX identity, nanosecond mtime, and ctime, or Windows file ID, LastWriteTime, and ChangeTime from exact named directory records. The final successful pass is a checkpoint rather than a durable source-tree transaction. POSIX keeps frozen inputs, maps, and captured streams in sealed anonymous memfds addressed through `/proc/self/fd/N`. The reservation, lock, candidate, publication alias, and parked old output remain named. DrvFS no-replace fallback uses a hard link followed by unlink, and the old-output fallback parks a verified hard link before replacement. A same-user compare-then-unlink race remains on POSIX. Verified source-only drift rolls back and cleans normally; ambiguous namespace state preserves the readable old output and leaves private residue for recovery. Focused WSL checks pass ordinary create and unchanged publication plus two restored-directory races with previous bytes, mtime, and zero residue intact. Together with the checked CupidC runner, the source fixed-point definitions are 36/7/42 on Linux and 24/7/29 on native Windows. Both checked seeds carry the command, and Make invokes it directly with the complete seed closure. POSIX Make rejects pre-existing symlinks at both parent components before creating missing directories. ADR 0377 records the source boundary, ADR 0382 records seed promotion, and ADR 0383 records the production handoff. |
| CupidObj | Observed | One freestanding transactional transform emits deterministic i386 `ET_REL` wrappers from exact binary input or canonical text, extracts initialized file-backed bytes from static i386 executables, emits the three installation-table source formats from typed path inventories, renders packed kernel-symbol source from canonical CupidDis text, validates sequential JPEG input, builds the pristine FAT16 disk template, authors the deterministic repository ISO fixture, and writes canonical Doom profile JSON from a bounded `CUPROF1` snapshot. Text wrapping converts CRLF pairs to LF and keeps lone carriage returns; binary wrapping never changes its input. Installation-source contracts cover exact bytes, malformed and duplicate paths, category mixing, one overflow-safe 512-path total across every request list, caller order across mixed home-asset extensions, complete wrapped-symbol uniqueness, deterministic repeats, constrained-output rollback, and same-job recovery. Kernel-symbol contracts add local, global, and weak text filtering, address/source-order sorting, first-address deduplication, exact Python-oracle parity, useful line diagnostics, constrained storage, transactional output, and a real CupidASM-to-CupidDis handoff. The checked seed carries `profile-manifest` authoring and exact tracked-image parity plus bounded manifest, path, parent, source, ECMA-119, Rock Ridge, and rollback contracts for `iso-fixture`. It also carries both source generators, transactional `wrap-jpeg`, and `disk-template`. The normal graph contains 175 text wrappers, eight direct binary wrappers, one CupidObj-validated JPEG wrapper, final kernel flattening, three installation-source generators, the kernel-symbol source generator, the disk-image template, ISO fixture, and guarded profile manifest. CupidObj participates in 192 transforms. The JPEG and kernel-symbol paths run inside typed CupidBuild transactions. It freezes the source and six-tool seed, runs checked `wrap-jpeg` under the original identity, verifies the exact payload and three identity symbols, applies an independent native sequential-JPEG parser, and publishes only after every guarded boundary still matches. The ISO path freezes the manifest and fixture bytes under ordinal native names, runs checked `iso-fixture` first, compares the complete candidate with an independent Python render, rechecks the seed and live inputs, and publishes under a per-output lock. The profile path runs inside typed CupidBuild: it derives `CUPROF1` from frozen inputs, runs checked CupidObj first, checks an independent native JSON renderer, and owns drift checks, locking, and publication. Windows and Linux produce the same 800,860-byte JPEG object with SHA-256 `74ab86d88302c90385bb0b858632b0d6c4ac983d6be28c976dd1a3a348204b3e`. The checked Linux seed carries the 397,068-byte CupidObj image with SHA-256 `00064758399b61ea6425d7a4e685ef4b41bb7e566d39b550e30abe9a5cf78de8`. The normal Make recipes use its `install-source`, `ksyms-source`, `wrap-jpeg`, `disk-template`, `iso-fixture`, and `profile-manifest` commands. The disk-image recipe requires exact parity with an independent Python template before Python preserves or creates FAT state. The ISO recipe requires exact parity with an independent Python render before publication. CupidBuild owns the profile transaction and its independent native render under ADR 0383. ADR 0204 records installation-source ownership, ADR 0206 records the linked-symbol contract, ADR 0222 records kernel-symbol generation, ADR 0223 records the preceding CupidObj seed, ADR 0224 records the final recipe transfer, ADR 0231 records JPEG validation, ADR 0235 records the JPEG recipe transfer, ADR 0238 records disk-image ownership, ADR 0239 records ISO source capability, ADR 0240 records seed carriage, and ADR 0241 records ISO production ownership. ADR 0242 records `profile-manifest` source support, ADR 0243 records its first carriage, and ADR 0244 records production ownership. ADRs 0280 and 0292 record preceding seeds, ADR 0312 records the preceding local-target seed, ADR 0318 records the preceding linked-image seed, ADR 0323 records the preceding code-anchor seed, ADR 0336 records the parent seed, and ADR 0353 records the paired v2 contract, ADR 0361 records the checked runner, ADR 0367 records the preceding pair, ADR 0368 records the JPEG handoff, ADR 0370 records the preceding pair, and ADR 0371 records the kernel-symbol handoff. GCC or Clang builds only the optional native executable. |
| Shared x86 instruction model | Observed | One freestanding typed 16/32-bit seam and one private flat catalogue serve encoding and decoding. The checked seed and source head have 604 rows, 249 canonical mnemonics, 64 registers, and fingerprint `55A8970F`. A fingerprint-bound every-form contract covers all 1,202 encodable legal-mode cases through the real encoder, exhaustive decoder, indexed decoder, and exact-form replay. It separately locks 12 aliases, four invalid rows, two illegal-mode rejections, all declared row flags, and 2,641 proper prefixes under digest `8C570035`. The catalogue includes canonical `SETP` and `SETNP` byte predicates. Six rows encode signed x87 `FILD` and `FISTP` memory operands at 16, 32, and 64 bits. The four SHRD rows encode canonical 16-bit and 32-bit SHRD with register or memory destinations and either an immediate byte or fixed CL count. Both modes honor operand-size and address-size overrides. Active checked-CupidC objects now decode their `shrd eax, edi, cl` sites directly. The forward x87 row encodes canonical `FSUB ST(1), ST(0)` as `DC E9` for corrected exponent range reduction. The four preceding x87 rows encode and decode 80-bit `FLD` and `FSTP` memory operands, i686 `FUCOMIP ST0, ST(i)`, and operand-free `FLDZ` for automatic `long double` values, comparisons, and truth tests. The complete i686 `CMOVcc` family covers sixteen canonical conditions, fourteen conventional aliases, 16-bit and 32-bit destinations, and same-width register or memory sources in either mode. Byte or immediate operands, mismatched widths, illegal prefixes, and truncated input have checked failure or recovery behavior. On the current kernel ELF corpus, 2,214 conditional moves now decode directly and the fallback `db` line count falls from 23,905 to 20,713 without the earlier downstream drift. Three-operand `IMUL` covers `69 /r` full immediates and `6B /r` sign-extended bytes for 16-bit and 32-bit register destinations with same-width register or memory sources. The encoder chooses the shortest exact form, requested-form replay preserves decoded bytes, and contracts cover both modes, operand-size overrides, every-byte truncation, invalid operands and prefixes, and recovery. Ordinary compiler padding covers plain `90`, operand-size-overridden `66 90`, and word or doubleword `0F 1F /0` register and memory operands under the usual addressing and segment rules. CupidASM applies mode-sized defaults to memory NOPs. A private 32-bit decoder exception recognizes only five complete Clang strings with two through six operand-size prefixes and an exact fixed tail. It reports an automatic form and cannot be requested from CupidASM or the encoder. All partial and nearby duplicate-prefix strings retain conservative invalid recovery. Contracts cover the nine ordinary lengths, five exact private lengths, semantic fields, canonical re-encoding, PAUSE separation, invalid group digits and prefixes, every-byte cuts, eight private near misses, and recovery. In 228 available i386 kernel objects, the two NOP slices cut fallback rows from 6,952 in 77 objects to 1,901 in 36 objects. The `RET imm16` form continues to encode and decode i386 cdecl structure-return cleanup as `C2 iw`; overflow and wrong-width contracts fail transactionally. Contracts also cover fields suitable for absolute or PC-relative relocation, mixed addressing, far, system, x87, and SSE2 instructions, typed MMX-ready operands and registers, conservative invalid, unknown, or truncated decoding, and transactional failures. CupidASM and CupidDis consume the full active surface. CupidC uses the same encoder for leaf functions, branches, direct or register-indirect calls, and structure-return epilogues, then uses the same decoder to verify those bytes. Both source-built contract stages rebuild the same 604-row catalogue. ADR 0207 records the forward-subtract capability, ADR 0208 records its seed carriage, ADR 0226 records SHRD, ADR 0228 records SHRD's first seed carriage, ADR 0252 records the x87 integer forms, ADR 0258 records the preceding checked seed, ADR 0259 records the parity predicates, ADR 0265 records their checked-seed carriage, and ADR 0298 records the every-form proof. Broader code generation remains. |
| Windows/Linux oracle baseline | Observed | Checked schema-v2 evidence at `1e079d1` independently reproduces 431 root, three user, and thirteen hosted artifacts on canonical Windows Clang/LLVM and Linux GCC/binutils hosts. Run one on each host passes the host suite and CupidC/CupidASM guest smokes; both runs pass all three root build/list gates, and the checked cross-host gate validates source/tool/capability/manifests/quality while correctly allowing platform suffixes and host-compiler bytes to differ. This is oracle evidence, not a checked Cupid seed or self-hosting stage. |
| Windows and Linux checked seeds | Partial | Both active v2 seeds bind revision `9d2529a718672edcd970f24960535db6ddbde5e4` and the 59-input snapshot `bb4f598b2f72140d82d01fbfdedc14e4c774965d08c155ca848596daf3aa054f`. The Linux manifest is 6,602 bytes with SHA-256 `30adaac167ee6cdde136ce5d957e6b4ca0b0a2bdc23ff376436634a6a0db027e`. The Windows manifest is 2,852 bytes with SHA-256 `6960e4cb8bd26c3711db85aede44655f0f9b83a0a2fc3612053bb5d91674ff6a` and binds the exact Linux manifest bytes. Linux candidates match 22 C objects, startup, and six images with 36/7/42 behavior. Windows candidates match 23 C objects, three assembly objects, and six images with 24/7/29 behavior. CupidBuild owns the guarded assembly, JPEG, kernel-symbol, kernel-flatten, profile, and 157 kernel compile transactions, 186 ordinary CupidObj calls, and two normal kernel links. Python still coordinates fixed points, verification, and the remaining publications. ADR 0393 records the active promotion and kernel compiler handoff; ADR 0383 records the earlier profile handoff. |
| Pre-stack-probe stage-two/stage-three byte identity | Historical evidence | The checked-seed harness compared all 19 C objects, startup, and all five Linux tools across stage two and stage three from one private captured source root. It also compared the five native Windows images and ran the 5/18/16 behavior matrix. The frozen 50-input closure has SHA-256 `5bfbca2cbe30f2fa4b638cbf462b306cc05dc50a4604fd887f89426dbe091e63`. The proof passed in 801.9 seconds. Its 38,164-byte report has SHA-256 `3c63664f08e7bcdc639a88ca6ada6cf5143100eac966d748660b65d537b01e10`. The matching native PE generation formed the preceding checked Windows execution seed. This proof predates stack-probe codegen and remains historical seed provenance. |
| Post-change stage-three/stage-four convergence | Observed/Partial | Both drivers treat stages two and three as transition generations, build stage four with stage three, and compare and behavior-test the final pair. Linux matches 22 C objects plus startup and six images with 36/7/42 failure, help, and success cases. Native Windows matches 23 C objects, three assembly objects, and six images with 24/7/29 cases. The cases include checked CupidC calls, typed kernel-symbol generation, kernel flattening, profile publication, closed compilation, and rollback. The preceding generation's CupidDis certifies every generated C object and startup object before linking. Each final-stage CupidDis strictly certifies all six corresponding images and rejects an entry-corrupted CupidBuild copy. Candidate proof and promoted-seed self-consumption are recorded separately in the bootstrap log. ADR 0336 records the parent pair, ADR 0345 records the six-tool plan, ADR 0346 records image certification, ADR 0353 records the v2 contract, ADR 0369 records the source capability, and ADR 0393 records the active carriage. Python-free coordination remains open. |
| Clean-checkout host independence | Partial | A clean checkout builds the OS disk, user programs and hosted SDK with checked Cupid tools. Windows runs the native PE32 seed for the OS, user builds and SDK installation. The Linux-target SDK build runs the rebuilt Linux tools through WSL on Windows. CupidBuild installs and verifies all 22 SDK artifacts. Python still schedules the SDK rebuild and compares fixed-point evidence. Both hosts have verified six-tool fixed points. Host compilers, NASM, GNU/LLVM `nm`, host ELF linkers and `objcopy` are optional development tools. |


User ABI profile selection now passes six new regressions and twenty ABI/profile
methods on each host. Both hosts pass 148 driver and 54 policy methods; the
full audit passes all 129 methods on each host.
The installed-seed Windows replay embeds the settled manual and passes native
artifact, user and private four-CPU smoke checks. Its image and 431 link inputs
match both proposed-seed builds. The raw kernel is 9,576,256 bytes and the
first-pass ELF is 9,675,196 bytes; only their measured policy rows change.
The updated ABI driver is a publication control input, so it correctly requires
a new complete publication. The proposed seeds remain uninstalled during that
rebuild. No compilation or link ownership changes in this repair.
