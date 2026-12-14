# Build the SDK manifest author in CupidBuild

The SDK worker compiles the manifest author from the same digest-checked
source bundle used for both contract generations. On Linux it links the
static author with stage four's startup, parser and runtime objects. On
Windows it supplies the compiled author object to the existing PE build,
which reuses the stage-four parser and keeps its native startup and runtime.

The worker validates and publishes its objects and ELF inside the private
SDK workspace. A changed bundle or missing link input stops preparation.
The author still runs on its native host, checks the same request and writes
the same manifest. Python starts the author and compares the result with
its independent oracle before CupidBuild installs the SDK.
