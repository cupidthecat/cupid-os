# Build the first host driver with the checked seed

The checked CupidBuild binaries already understand the Linux and Windows
generation requests. A small bootstrap program lets us use those commands
without first replacing the checked binaries.

[The host Makefile](../../bootstrap/host/Makefile) builds that program
with the checked Cupid tools and the platform runtime. The program uses
CupidBuild's file observer, seed readers, SHA-256 and process runner.
It checks both manifests against the repository release, captures the
source files and writes the requests consumed by each generation.
The closed tables in `bootstrap/host` carry names and job order. They
contain no source hashes or machine paths. The test reader compares
them against both existing build plans.

The SDK uses a Linux worker. CupidBuild gives the stage-four compiler
a ten-file bundle for the worker, then hands the worker the complete
input inventory. Windows still needs WSL for the Linux SDK. The native
Windows toolchain uses the checked PE32 tools throughout.

The Linux publisher needs a rename that fails if the destination exists.
That operation failed on the Windows drive mounted in WSL. On those
drives, stage four verifies the candidate and the checked Windows
CupidBuild installs it. On a Linux filesystem stage four does both jobs.

Keep source convergence separate from release qualification. Editing
the compiler can change its executable while stages three and four
still agree. The old release comparison would reject that development
build. It remains available as an independent test. Only an explicit
seed promotion can change the binaries used by normal OS builds.

[Build instructions](../bootstrap/HOST-BUILDS.md)
