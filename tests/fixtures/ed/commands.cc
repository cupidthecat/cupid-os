/**
 * @file commands.cc
 * @brief Exercise the installed ed command interpreter on a private disk.
 *
 * Check marks, undo, substitutions and line moves. Failed writes and
 * rejected input must preserve the buffer. Write and append the staged
 * source so the host can compare both copies after shutdown.
 */

#define main ed_interactive_main
#include "/bin/ed.cc"
#undef main

int check_ed_commands() {
    char *path = "/home/edtest.txt";
    char *sample = "yes\r\nno\nyes\nyes\nno";
    int size = strlen(sample);
    char original[40];
    if (vfs_write_all(path, sample, size) != size || ed_read_at(path, 0, 1) != size || ed_nlines != 5)
        return 1;
    ed_exec_cmd("2ka");
    ed_exec_cmd("g/yes/d");
    if (ed_nlines != 2 || ed_marks[0] != 1 || !ed_dirty)
        return 2;
    ed_exec_cmd("u");
    if (ed_nlines != 5 || ed_marks[0] != 2 || ed_dirty)
        return 3;
    ed_exec_cmd("1s/^/prefix/");
    ed_exec_cmd("1s/.*yes$/&!/");
    ed_exec_cmd("1s/$/end/");
    if (strcmp((char *)ed_lines[0], "prefixyes!end"))
        return 4;
    ed_exec_cmd("2,4t2");
    if (ed_nlines != 8 || strcmp((char *)ed_lines[2], "no") || strcmp((char *)ed_lines[3], "yes"))
        return 5;
    ed_exec_cmd("1,2m8");
    if (ed_marks[0] != 8)
        return 6;
    ed_exec_cmd("7,8j");
    if (ed_nlines != 7 || strcmp((char *)ed_lines[6], "prefixyes!endno"))
        return 7;
    int fd = vfs_open(path, 0);
    if (fd < 0)
        return 8;
    ed_exec_cmd("wq /home/edtest.txt");
    vfs_close(fd);
    if (ed_quit || !ed_dirty || vfs_read_all(path, original, size) != size || memcmp(original, sample, size))
        return 9;
    ed_exec_cmd("E /home/ed-missing.txt");
    if (ed_nlines != 7 || !ed_dirty)
        return 10;
    char binary[3];
    binary[0] = 'a';
    binary[1] = 0;
    binary[2] = 'b';
    if (vfs_write_all("/home/edbin", binary, 3) != 3)
        return 11;
    ed_exec_cmd("E /home/edbin");
    if (ed_nlines != 7 || !ed_dirty)
        return 12;

    if (ed_read_at("/disk/s.txt", 0, 1) < 0)
        return 13;
    int written = ed_write_file("/home/edout.txt", 1, ed_nlines);
    if (written < 0 || ed_write_range("/home/edout.txt", 1, ed_nlines, 1) != written)
        return 14;
    serial_printf("[ed-check] saved %d bytes twice from %d lines\n", written, ed_nlines);
    return 0;
}

void main() {
    int rc = check_ed_commands();
    if (rc)
        serial_printf("[ed-check] failed check %d\n", rc);
    else
        serial_printf("[ed-check] passed\n");
}
