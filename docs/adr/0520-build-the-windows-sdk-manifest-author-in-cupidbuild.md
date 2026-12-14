# Build the Windows SDK manifest author in CupidBuild

The current SDK worker produces both the Linux ELF and the Windows PE.
The Windows build uses stage four's CupidC, CupidASM and CupidLD. It
compiles the author and runtime from the frozen SDK bundle and checks
the startup source against its captured digest before assembly. The
worker reuses the stage-four parser object and validates the PE entry
point and imports before publishing the executable.

The Windows build schedules the two compiles and assembly within the
requested worker limit. It links only after all three jobs succeed.
Windows runs the resulting PE directly. The independent Python check
still compares the authored manifest with the fixed-point evidence.
