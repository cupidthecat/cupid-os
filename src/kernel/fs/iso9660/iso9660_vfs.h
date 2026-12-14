/**
 * @file iso9660_vfs.h
 * @brief Mount read-only ISO 9660 images through the virtual filesystem.
 *
 * The operations table connects VFS calls to the ISO reader. A loop
 * device supplies blocks from the image file named at mount time.
 */

#ifndef ISO9660_VFS_H
#define ISO9660_VFS_H

#include "vfs.h"

/* Returns the fs_ops struct to pass to vfs_register_fs. */
vfs_fs_ops_t *iso9660_vfs_get_ops(void);

#endif
