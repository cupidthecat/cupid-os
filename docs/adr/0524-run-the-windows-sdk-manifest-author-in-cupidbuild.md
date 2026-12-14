# Run the Windows SDK manifest author in CupidBuild

The SDK worker uses stage four's CupidC, CupidASM and CupidLD to build
a private Windows launcher. It checks the five startup files against
their captured digests and links the launcher with the checked Unicode
CupidBuild profile.

The launcher freezes the Windows author and its request, captures the
report and stages it in the SDK publication directory. A failed author
leaves the previous report in place. Linux uses the same execution step
in its existing SDK worker. Python compares the result on both hosts
before CupidBuild installs the SDK.
