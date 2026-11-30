# Store large HomeFS files in blocks

The installed source build compiled and linked its kernel, then failed
while staging Freedoom. The output file had reached 32 MiB in memory.
Growing its backing buffer required one contiguous 64 MiB allocation,
which failed while the old buffer and checkout were still live.

Use a small contiguous buffer for files up to 64 KiB. Large files use
64 KiB blocks addressed through a pointer table. Reserve every new block
before changing the file's backing storage. If allocation fails, free the
new blocks and keep the previous data and size.

Reads, writes, FAT imports, and restores walk the backed bytes one block
at a time. The snapshot writer emits the same HFS1 dense or sparse
records. A sparse file still supplies zeros after the last backed byte.
