# Check the full extent of saved shell executables

The old corpus test read 20 bytes per file. Browser passed even though
the 1 MiB RAMFS limit cut off its data segment. Replaying the test with
segment and file length checks caught exactly that failure.

RAMFS now allows 10 MiB per file. That covers the shell compiler's 1 MiB
of code, 8 MiB of data, headers and alignment. A large write allocates
the needed extent. Small appends can double the existing buffer. Only
gaps exposed by a seek need clearing, even when the buffer already fits.

The writer reports write and close failures. The guest checks the entry
point, load segments, permissions and file length against the shell ELF
layout. The host also checks each successful close in command order.
These checks catch truncation. They cannot detect a change to a payload
byte that leaves the file size intact.

[Guest results](../bootstrap/LOG.md)
