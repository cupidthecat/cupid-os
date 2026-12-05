# Run the Linux SDK manifest author in CupidBuild

The current Linux SDK worker freezes the built i386 author and its request
before running them. It captures the author's standard output and stages
it as `publication/manifest.json`. A failed author leaves any earlier
staged report intact. The worker allows up to 1 MiB of manifest data and
uses the existing six-minute tool deadline.

Python compares the report with its own evidence before CupidBuild can
install the SDK. On Windows, Python starts the native PE author.
