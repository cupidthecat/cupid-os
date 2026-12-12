/**
 * @file fat16_vfs.h
 * @brief Expose FAT16 operations to the virtual filesystem.
 *
 * The kernel registers the operations table returned here. The adapter
 * turns VFS open requests into checked FAT16 file opens.
 */

#ifndef FAT16_VFS_H
#define FAT16_VFS_H

#include "vfs.h"

/**
 * Return the VFS operations struct for the fat16 filesystem type.
*/
vfs_fs_ops_t *fat16_vfs_get_ops(void);

#endif /* FAT16_VFS_H */
