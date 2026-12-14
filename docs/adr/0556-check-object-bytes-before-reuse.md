# Check object bytes before reuse

The kernel build forces each object to rebuild because checkouts can put
old objects beside newer sources with the same modification time. Keep
that behavior for `make all`. Add `make incremental` for repeat builds.

The seed-built driver reads the CupidDis link order. It pairs 239 direct
C objects and 187 embedded files with their inputs. The shared key covers
the host, release, recipes, driver source, ordered list and header profile.
The profile generator runs before planning and again before recording.
Make still handles ordinary prerequisites, generated sources, assembly,
linking, artifact sizes and disk publication.

The driver checks the receipt length and SHA-256, then reads each eligible
source and object. Removing the forced dependency alone still rebuilt
everything after touching the Makefile. CupidBuild keeps the timestamp
when it writes identical bytes. Instead, pass GNU Make `-o` for each
verified object. Missing or damaged objects rebuild. A changed profile
invalidates every pair.

After a successful build the driver compares the source digest with the
one from planning and publishes a new receipt through CupidBuild’s
candidate writer. The first prototype wrote a private input instead of
a candidate. The publication guard rejected it.

This file is a local build cache. Keep one writer per checkout, just as
for kernel builds. Run `make all` after changing seed paths or when the
origin of the output directory is unknown. A release check still needs
a fresh build.
