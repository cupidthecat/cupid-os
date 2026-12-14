/**
 * @file ramfs.h
 * @brief Mount an in-memory filesystem and populate it with boot files.
 *
 * The loader can copy data into a mounted instance and keep ownership
 * of the original bytes. The file size limit allows room for shell ELFs.
 */

#ifndef RAMFS_H
#define RAMFS_H

#include "types.h"
#include "vfs.h"

/** Maximum file size for writes and seeks. */
/* A saved shell ELF can contain 1 MiB of code, 8 MiB of data and headers. */
#define RAMFS_MAX_DATA (10u * 1024u * 1024u)

/* Get the VFS operations struct for ramfs */
vfs_fs_ops_t *ramfs_get_ops(void);

/* Add a pre-populated file to a mounted ramfs instance.
 * `fs_private` is the ramfs instance from mount.
 * CupidObj's bin/ inputs are installed according to their runtime role.
 * The caller keeps ownership of the original bytes. */
int ramfs_add_file(void *fs_private, const char *path,
                   const void *data, uint32_t size);

#endif /* RAMFS_H */
