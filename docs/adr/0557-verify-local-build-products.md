# Verify local build products before skipping their recipes

Plain Make at the checkout root and single image or run goals use the
incremental path. Explicit `make all` retains the forced release build
from [ADR 0556](0556-check-object-bytes-before-reuse.md). Combined goals,
dry runs and custom seed paths retain the release graph.

The checked seed compiles and links a local CupidBuild. The helper,
source staging tool and bootstrap driver share host assembly for memory
copies, fills and SHA-256 compression. The local publisher runs the
checked tools. No seed is replaced. The booted OS and SDK keep their own
runtime implementations.

The driver reads the same per-source dependency table as the kernel
compiler. Hash shared headers once per observation. Keep the complete
profile for Doom and any compiler input missing from the table. The
driver checks the ordered link inputs, products of both links, generated
sources, assembly, bootloader, policy and raw kernel. A kernel miss
forces the intermediate recipes because unchanged timestamps can conceal
damaged generated files. A verified kernel allows disk-only publication.
The standard disk also requires matching ISO inputs and a full 200 MiB
digest. Other disk configurations always run the publisher.

Keep one writer per checkout. A receipt is a local build record. A
release or an untrusted output directory still calls for `make all`.
New output shapes or additional link and image inputs must be included
in these checks before enabling reuse for them.
