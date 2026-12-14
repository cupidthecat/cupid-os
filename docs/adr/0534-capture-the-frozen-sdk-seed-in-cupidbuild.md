# Capture the frozen SDK seed in CupidBuild

CupidBuild opens the frozen seed manifest and six tools with the same
file observer it uses for the source and stage files. It checks their
sizes and SHA-256 digests against the seed context Python verified.
A missing or changed seed file stops publication of the request.

The private SDK plan carries the expected bootstrap source digest and
seed path. CupidBuild supplies the manifest bytes and observations,
ordered by filename, in the existing author request format. Older plans
can still replay a prepared seed tail. Python freezes the seed and
independently checks the authored manifest and fixed-point evidence.

[Implementation and test evidence](../bootstrap/LOG.md)
