/**
 * @file textfile.h
 * @brief Save editor text through the VFS.
 *
 * The helper handles file replacement and cleans up temporary paths after
 * failed renames.
 */

#pragma once

/* HomeFS can publish a complete edit in one snapshot. A fallback mount
 * under /home may only support staging the file and renaming it. */
int text_write_file(char *path, char *data, int size) {
    if (strncmp(path, "/home/", 6) != 0)
        return vfs_write_all(path, data, size);

    int replaced = vfs_replace(path, data, size);
    if (replaced != -38) /* VFS_ENOSYS */
        return replaced;

    char temp[32];
    strcpy(temp, "/home/.edit-00000000-00");
    char *digits = "0123456789abcdef";
    unsigned int token = (unsigned int)temp;
    int i = 19;
    while (i >= 12) {
        temp[i] = digits[token & 15];
        token = token >> 4;
        i = i - 1;
    }
    int attempt = 0;
    int st[2];
    while (attempt < 256) {
        temp[21] = digits[attempt >> 4];
        temp[22] = digits[attempt & 15];
        if (strcmp(path, temp) != 0 && vfs_stat(temp, st) == -2) {
            int result = vfs_write_all(temp, data, size);
            if (result == size) {
                result = vfs_rename(temp, path);
                if (result == 0)
                    return size;
            }
            vfs_unlink(temp);
            return result < 0 ? result : -1;
        }
        attempt = attempt + 1;
    }
    return -1;
}
