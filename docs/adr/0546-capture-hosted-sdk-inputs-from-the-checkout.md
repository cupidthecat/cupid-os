# Capture hosted SDK inputs from the checkout

CupidBuild reads the SDK sources from the checkout into its guarded
source bundle. Each entry must match the size and SHA-256 in the source
request. The worker retains the checkout until publication, so drift
prevents it from installing a new bundle.

The manifest request reads source observations from the checkout and
stage products from the private workspace. The Windows startup
assemblies also come from the checkout. CupidBuild freezes each one
and checks its recorded digest before handing it to CupidASM.

Python starts the bootstrap, records the input identities and prepares
a closed ten-file bundle to compile the first SDK worker. Both contract
generations and their manifest use the CupidBuild path. Older seeds
keep the private-tree path.

[Implementation and test evidence](../bootstrap/LOG.md)
