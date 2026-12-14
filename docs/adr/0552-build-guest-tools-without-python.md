# Build the guest tools without Python

Make creates the guest output directory with the host shell. The checked
compiler needs its parent directory to exist before it writes the first
object. The Windows rule also handles a forced rebuild with an existing
directory.

The Linux test harness links the same startup object as before. The
generic CupidBuild runner accepts only CupidC, CupidObj and CupidLD.
The dedicated assembly command accepts the Linux startup source and
publishes the ELF32 object through the checked seed transaction. A bad
instruction leaves the previous object in place.

Python still runs the host checks, prepares the source disk and starts
the hosted SDK rebuild. The optional guest targets sit outside the
457 steps in the supported host build audit.

[Verification](../bootstrap/LOG.md)
