# Cupid OS

Cupid OS is a standalone x86 operating system with a graphical desktop,
shells, persistent filesystems, networking, and its own development tools.
The current kernel and executable format target 32-bit i386.

The normal build uses checked CupidC, CupidASM, CupidLD, CupidObj, CupidDis,
and CupidBuild seeds. GCC and NASM are optional comparison tools. The
toolchain can rebuild itself on Linux and Windows. Inside Cupid OS,
CupidBuild has rebuilt the bootable release and reproduced the 384 MiB
editable work disk byte for byte. It keeps the source for the OS and all
six tools under `/home/project`.
[Build inside Cupid OS](wiki/Rebuild-Cupid-OS.md)

## Build and run

Install GNU Make, Python 3.10 or later and QEMU (`qemu-system-i386`).
See the [getting started guide](wiki/Getting-Started.md) for platform setup.

```sh
make run
```

Run `make` to build the same 384 MiB `cupidos.img` without starting QEMU.
The default disk includes the editable project and the guest toolchain.
Open Terminal with `Ctrl+Alt+T` and try a small rebuild.

```text
cd /home/project/src/user
exec /disk/b
exec build/hello.elf
```

Edit Paint at `/home/project/src/apps/paint/paint.cc`. Run `exec /disk/b`
from `/home/project` to build a release with your changes. The
[guest build guide](wiki/Rebuild-Cupid-OS.md) covers tool rebuilds and
booting the result.

## Documentation

- [Getting started](wiki/Getting-Started.md) and [host builds](wiki/Host-Builds.md)
- [Architecture](wiki/Architecture.md) and [source layout](wiki/Source-Layout.md)
- [Installed filesystem](wiki/Filesystem.md#shipped-files)
- [Cupid Toolchain reference](wiki/Cupid-Toolchain-Reference.md)
- [Installed manual index](cupidos-txt/00INDEX.CTXT) and [CupidBuild manual](cupidos-txt/19BUILD.CTXT)
- [Bootstrap history and decisions](wiki/Bootstrap-history.md)

## License

[GNU General Public License v3.0](LICENSE).
Built in dedication to Terry A. Davis and TempleOS.
