# Select Cupid language mode in guest compiler jobs

The standalone compiler and CupidBuild compile lists accept `cupid` as a
profile line. The option selects the shared Cupid preprocessor and
frontend, as `--cupid` does for the hosted compiler. Single objects, ISO
bundles and compile lists use the same profile parser.

C11 stays the default. The profile rejects repeated `cupid` lines and
rejects combining `cupid` with `doom` in either order. The in-kernel shell
JIT has its own compiler and is outside this profile selection.
