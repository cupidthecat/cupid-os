# Relink after editing one kernel file

This example replaces the RAMFS object and keeps the rest of a known
build. Use it for a change confined to `src/kernel/fs/ramfs/ramfs.cc`. Run a full
build after a shared header, toolchain, layout, asset or build option
changes. CupidBuild uses the objects listed in the job without checking
which sources changed.

## Keep the first build

On the work disk, the usual `objects tmp` setting keeps the intermediate
objects in `/tmp` until reboot. To keep them across boots, remove that
line from `/home/project/kernel-project.job` before a full build. Run
`exec /disk/b` from `/home/project` and let it finish. Keeping all the
objects on HomeFS takes more time and disk space.

Each row after `objects` in `bootstrap/guest/kernel.layout` corresponds
to a numbered object, starting at `i000.o`. These numbers are specific
to that layout. Keep the same source tree, object set and layout together.

## Generate the link order

Set up [the RAMFS compile job](Rebuild-Cupid-OS#check-a-kernel-change) in `/home/parts`. Save the following
shell CupidC program as `/home/parts/plan.cc`. It uses the persistent
objects under `/home/project/build`. If the full build used `objects tmp`
and you have not rebooted, change just the `strcat` line containing
`/home/project/build/` to `strcat(job, "/tmp/");`.

```c
char layout[65536];
char job[32768];

void main() {
    int size = vfs_read_text("/home/project/bootstrap/guest/kernel.layout", layout, sizeof(layout));
    if (size <= 0 || size >= sizeof(layout) - 1) return;
    char *row = strstr(layout, "\nobjects\n");
    if (!row) return;
    row = row + 9;
    strcpy(job, "root /home/project\noutput /home/parts\n");
    int i = 0;
    int changed = 0;
    while (*row) {
        char *end = strchr(row, '\n');
        if (!end || end == row || i >= 511) return;
        *end = 0;
        if (!strcmp(row, "kernel /kernel/fs/ramfs.cc")) {
            strcat(job, "/home/parts/ramfs.o\n");
            changed++;
        } else {
            char name[] = "i000.o\n";
            name[1] = '0' + i / 100;
            name[2] = '0' + i / 10 % 10;
            name[3] = '0' + i % 10;
            strcat(job, "/home/project/build/");
            strcat(job, name);
        }
        row = end + 1;
        i++;
    }
    int n = strlen(job);
    if (changed == 1 && vfs_write_all("/home/parts/link.job", job, n) == n)
        print("Saved link.job\n");
}
```

Run `cc /home/parts/plan.cc` once. Wait for `Saved link.job`. If it
doesn't appear, stop and check the layout and output directory before
using any earlier job. The job substitutes `/home/parts/ramfs.o` at the
same position as the original object.

## Recompile and link

Save these four lines as `/home/parts/cupidbuild.job`. This replaces
only the scratch plan. It uses the `kernel.job` you created earlier.

```text
compile-list
kernel.job
kernel
link.job
```

After each edit to `ramfs.cc`, run the following in Terminal.

```text
cd /home/parts
exec /disk/b
```

CupidBuild compiles RAMFS, reassembles the bootloader, links
`pass1.elf`, regenerates and compiles the symbol table, then writes
`kernel.elf`, `kernel.bin` and `disk-prefix.img` under `/home/parts`.
A missing object stops the link. Check the first failing path in the
serial log and make sure the object directory matches the last build.

The prefix contains the boot code and kernel. For a release with the ISO
and Freedoom, use the [full release plan](Rebuild-Cupid-OS#build-a-bootable-release). It picks up changes
outside RAMFS and stages the files on FAT16.
