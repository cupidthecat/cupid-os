# CTool

CTool is the shared library behind the Cupid command drivers and guest
workers. It manages jobs, scratch storage, bounded buffers, logical
paths, and diagnostics. It also defines the interfaces for passing
bytes between the tools and the host or guest filesystem adapters.

A driver opens a job with `ctool_job_open`, using a configuration with
adapter callbacks and limits. It loads the source through that job and
passes the bytes to the parser, assembler, or reader. It can render
diagnostics before closing the job. Copy any data needed after close
into storage owned by the caller.

The default job allows 4 MiB per source, 8 MiB of arena storage, and
16 MiB of output. Logical paths allow 4,096 bytes and a job can record
256 diagnostics. Individual tools can select different limits.

## Run the core checks

Build the native contract runner from the staged tree with a host C
compiler. Run from the checkout on Linux or WSL.

```sh
make seed-tree
make -C build/seed/toolchain build/core-contract
build/seed/toolchain/build/core-contract foundations
build/seed/toolchain/build/core-contract paths
build/seed/toolchain/build/core-contract diagnostics
build/seed/toolchain/build/core-contract limits
```

On Windows, use `build/core-contract.exe` as the Make target and run
`build/seed/toolchain/build/core-contract.exe` with the same arguments.

For an allocation or limit failure, check the specific job's limits
and input size. For a path failure, check the adapter's logical root
and the path spelling. The common types and job interface live in
`toolchain/shared/ctool.h`. [Toolchain walkthrough](Cupid-Toolchain-Reference)
