// help: Move or rename files
// help: Usage: mv <source> <dest>
// help: If <dest> is a directory, moves the file into it.
// help: Supports both relative and absolute paths.
// help: Examples:
// help:   mv old.txt new.txt
// help:   mv report.txt /tmp/

/**
 * @file mv.cc
 * @brief Move or rename a VFS entry.
 *
 * The command appends the original filename when the destination is a
 * directory.
 */

#define MV_PATH_SIZE 512

int mv_resolve_path(char *path, char *resolved) {
    int length = strlen(path);
    if (path[0] != '/') {
        char *cwd = (char *)get_cwd();
        int cwd_length = strlen(cwd);
        length += cwd_length;
        if (cwd_length > 0 && cwd[cwd_length - 1] != '/')
            length++;
    }
    if (length >= MV_PATH_SIZE)
        return 0;
    resolve_path(path, resolved);
    return 1;
}

char *basename(char *path) {
    int i = strlen(path) - 1;
    while (i >= 0) {
        if (path[i] == '/')
            return path + i + 1;
        i = i - 1;
    }
    return path;
}

int append_filename(char *dst, char *dir, char *fname) {
    int dir_length = strlen(dir);
    int separator = dir_length > 0 && dir[dir_length - 1] != '/';
    if (dir_length + separator + strlen(fname) >= MV_PATH_SIZE)
        return 0;
    int i = 0;
    int di = 0;
    while (dir[di]) {
        dst[i] = dir[di];
        i = i + 1;
        di = di + 1;
    }
    if (i > 0 && dst[i - 1] != '/') {
        dst[i] = '/';
        i = i + 1;
    }
    int fi = 0;
    while (fname[fi]) {
        dst[i] = fname[fi];
        i = i + 1;
        fi = fi + 1;
    }
    dst[i] = 0;
    return 1;
}

void main() {
    char *args = (char *)get_args();
    if (strlen(args) == 0) {
        println("Usage: mv <source> <dest>");
        return;
    }
    char src_arg[MV_PATH_SIZE];
    int ai = 0;
    int si = 0;
    while (args[ai] == ' ')
        ai = ai + 1;
    while (args[ai] && args[ai] != ' ') {
        if (si >= MV_PATH_SIZE - 1) {
            println("mv: source path is too long");
            return;
        }
        src_arg[si] = args[ai];
        si = si + 1;
        ai = ai + 1;
    }
    src_arg[si] = 0;
    while (args[ai] == ' ')
        ai = ai + 1;
    char dst_arg[MV_PATH_SIZE];
    int di = 0;
    while (args[ai] && args[ai] != ' ') {
        if (di >= MV_PATH_SIZE - 1) {
            println("mv: destination path is too long");
            return;
        }
        dst_arg[di] = args[ai];
        di = di + 1;
        ai = ai + 1;
    }
    dst_arg[di] = 0;
    if (strlen(src_arg) == 0 || strlen(dst_arg) == 0) {
        println("mv: missing operand");
        return;
    }
    char abs_src[MV_PATH_SIZE];
    char abs_dst[MV_PATH_SIZE];
    if (!mv_resolve_path(src_arg, abs_src) || !mv_resolve_path(dst_arg, abs_dst)) {
        println("mv: resolved path is too long");
        return;
    }
    char stat_buf[8];
    int st = vfs_stat(abs_dst, stat_buf);
    if (st >= 0) {
        if (stat_buf[4] == 1) {
            char *fname = basename(abs_src);
            char full_dst[MV_PATH_SIZE];
            if (!append_filename(full_dst, abs_dst, fname)) {
                println("mv: destination path is too long");
                return;
            }
            int ci = 0;
            while (full_dst[ci]) {
                abs_dst[ci] = full_dst[ci];
                ci = ci + 1;
            }
            abs_dst[ci] = 0;
        }
    }
    int result = vfs_rename(abs_src, abs_dst);
    if (result < 0) {
        print("mv: cannot move '");
        print(src_arg);
        print("' to '");
        print(dst_arg);
        println("': failed");
    }
}
