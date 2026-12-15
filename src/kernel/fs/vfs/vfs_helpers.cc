/**
 * @file vfs_helpers.cc
 * @brief Read, write and copy complete files through the VFS.
 *
 * Transfers use chunks of up to 8 KiB. Before truncating a copy
 * destination, compare both paths with repeated slashes removed.
 */

#include "vfs_helpers.h"
#include "string.h"
#include "vfs.h"

static int vfs_helpers_canonical_path(const char *path, char output[VFS_MAX_PATH]) {
    uint32_t input = 0;
    uint32_t length = 0;
    if (!path || path[0] != '/')
        return VFS_EINVAL;

    while (path[input]) {
        if (path[input] == '/') {
            while (path[input] == '/')
                input++;
            if (length == 0 || output[length - 1] != '/') {
                if (length + 1 >= VFS_MAX_PATH)
                    return VFS_EINVAL;
                output[length++] = '/';
            }
            continue;
        }
        if (length + 1 >= VFS_MAX_PATH)
            return VFS_EINVAL;
        output[length++] = path[input++];
    }

    if (length > 1 && output[length - 1] == '/')
        length--;
    output[length] = '\0';
    return VFS_OK;
}

/* vfs_read_all */

int vfs_read_all(const char *path, void *buffer, uint32_t max_size) {
    if (!path || !buffer)
        return VFS_EINVAL;

    /* Check file size first */
    vfs_stat_t st;
    int rc = vfs_stat(path, &st);
    if (rc < 0)
        return rc;

    if (st.size > max_size)
        return VFS_ENOSPC;

    int fd = vfs_open(path, O_RDONLY);
    if (fd < 0)
        return fd;

    uint32_t total = 0;
    while (total < st.size) {
        uint32_t chunk = st.size - total;
        if (chunk > 8192)
            chunk = 8192;
        int r = vfs_read(fd, (char *)buffer + total, chunk);
        if (r < 0) {
            vfs_close(fd);
            return r;
        }
        if (r == 0 || (uint32_t)r > chunk) {
            vfs_close(fd);
            return VFS_EIO;
        }
        total += (uint32_t)r;
    }

    int close_rc = vfs_close(fd);
    if (close_rc < 0)
        return close_rc;
    return (int)total;
}

/* vfs_write_all */

int vfs_write_all(const char *path, const void *buffer, uint32_t size) {
    if (!path || (!buffer && size > 0))
        return VFS_EINVAL;

    int fd = vfs_open(path, O_WRONLY | O_CREAT | O_TRUNC);
    if (fd < 0)
        return fd;

    uint32_t total = 0;
    while (total < size) {
        uint32_t chunk = size - total;
        if (chunk > 8192)
            chunk = 8192;
        int w = vfs_write(fd, (const char *)buffer + total, chunk);
        if (w < 0) {
            vfs_close(fd);
            return w;
        }
        if (w == 0 || (uint32_t)w > chunk) {
            vfs_close(fd);
            return VFS_EIO;
        }
        total += (uint32_t)w;
    }

    int close_rc = vfs_close(fd);
    if (close_rc < 0)
        return close_rc;
    return (int)total;
}

/* vfs_read_text */

int vfs_read_text(const char *path, char *buffer, uint32_t max_size) {
    if (!path || !buffer || max_size == 0)
        return VFS_EINVAL;

    /* Reserve one byte for null terminator */
    int r = vfs_read_all(path, buffer, max_size - 1);
    if (r < 0)
        return r;

    buffer[r] = '\0';
    return r;
}

/* vfs_write_text */

int vfs_write_text(const char *path, const char *text) {
    if (!path || !text)
        return VFS_EINVAL;

    uint32_t len = (uint32_t)strlen(text);
    return vfs_write_all(path, text, len);
}

/* vfs_copy_file */

int vfs_copy_file(const char *src, const char *dest) {
    if (!src || !dest)
        return VFS_EINVAL;

    char canonical_src[VFS_MAX_PATH];
    char canonical_dest[VFS_MAX_PATH];
    int canonical_rc = vfs_helpers_canonical_path(src, canonical_src);
    if (canonical_rc < 0)
        return canonical_rc;
    canonical_rc = vfs_helpers_canonical_path(dest, canonical_dest);
    if (canonical_rc < 0)
        return canonical_rc;
    if (strcmp(canonical_src, canonical_dest) == 0)
        return VFS_EINVAL;

    /* Get source file size */
    vfs_stat_t st;
    int rc = vfs_stat(src, &st);
    if (rc < 0)
        return rc;
    if (st.type != VFS_TYPE_FILE)
        return st.type == VFS_TYPE_DIR ? VFS_EISDIR : VFS_EINVAL;

    int src_fd = vfs_open(src, O_RDONLY);
    if (src_fd < 0)
        return src_fd;

    int dst_fd = vfs_open(dest, O_WRONLY | O_CREAT | O_TRUNC);
    if (dst_fd < 0) {
        vfs_close(src_fd);
        return dst_fd;
    }

    char buf[512];
    uint32_t total = 0;
    while (total < st.size) {
        uint32_t chunk = st.size - total;
        if (chunk > 512)
            chunk = 512;
        int r = vfs_read(src_fd, buf, chunk);
        if (r < 0) {
            vfs_close(dst_fd);
            vfs_close(src_fd);
            return r;
        }
        if (r == 0 || (uint32_t)r > chunk) {
            vfs_close(dst_fd);
            vfs_close(src_fd);
            return VFS_EIO;
        }
        uint32_t written = 0;
        while (written < (uint32_t)r) {
            uint32_t remaining = (uint32_t)r - written;
            int w = vfs_write(dst_fd, buf + written, remaining);
            if (w < 0) {
                vfs_close(dst_fd);
                vfs_close(src_fd);
                return w;
            }
            if (w == 0 || (uint32_t)w > remaining) {
                vfs_close(dst_fd);
                vfs_close(src_fd);
                return VFS_EIO;
            }
            written += (uint32_t)w;
        }
        total += (uint32_t)r;
    }

    int dst_close_rc = vfs_close(dst_fd);
    int src_close_rc = vfs_close(src_fd);
    if (dst_close_rc < 0)
        return dst_close_rc;
    if (src_close_rc < 0)
        return src_close_rc;
    return (int)total;
}
