# Capture SDK author observations in CupidBuild

The SDK plan gives CupidBuild the paths for the published artifacts and
the two frozen source lists. CupidBuild records their sizes and digests
while it retains both generations of the stage files. It writes the
author request under the existing publication lock after the entire
capture succeeds.

The author reads the same request format. Python supplies the checked
seed evidence and expected bootstrap source digest, and independently
checks the resulting manifest.
