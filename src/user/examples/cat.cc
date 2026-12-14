/**
 * @file cat.cc
 * @brief Print the HomeFS readme from a user process.
 *
 * The example opens /home/readme.txt directly and prints it in chunks.
 * It reports a missing file separately from a failed open.
 */

#include "../cupid.h"

void _start(cupid_syscall_table_t *sys) {
    cupid_init(sys);

    const char *path = "/home/readme.txt";

    cupid_stat_t st;
    if (stat(path, &st) < 0) {
        print("cat: ");
        print(path);
        print(": no such file\n");
        exit();
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        print("cat: cannot open ");
        print(path);
        print("\n");
        exit();
    }

    char buf[512];
    int n;
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        print(buf);
    }

    close(fd);
    exit();
}
