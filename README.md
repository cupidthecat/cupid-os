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
[Build inside Cupid OS](docs/bootstrap/README.md#build-inside-cupid-os)

## Build and run

Install GNU Make and QEMU (`qemu-system-i386`) to build and boot the disk image.
[Rebuild the host tools](docs/bootstrap/HOST-BUILDS.md) with GNU Make and the
checked Cupid tools. Python prepares the first editable work disk and runs
optional host checks.
See the [getting started guide](wiki/Getting-Started.md) for platform setup.

```sh
make run
```

Run `make` to build `cupidos.img` without starting QEMU. Both commands
check previous outputs for reuse. Use `make all` for a forced rebuild
with the release tools. See [host builds](docs/bootstrap/HOST-BUILDS.md#rebuild-the-os-after-an-edit)
for parallelism and cache settings.

Press `Ctrl+Alt+T` in the desktop to open
[Terminal](wiki/Desktop-Environment.md#gui-terminal). Try [writing and assembling a file](wiki/Shell-Commands.md#redirect-output)
or [running a CupidC program](wiki/User-Programs.md). Edit the bundled
programs in `src/apps/bin`. The kernel installs them in `/bin` at boot.

Edit the [source tree](docs/bootstrap/SOURCE-LAYOUT.md) under `src` and
`toolchain`. The [shell](src/kernel/lang/shell) keeps terminal input, command
lookup and built-ins in separate files. The [shell compiler](src/kernel/lang/cupidc)
uses the same [parser](src/kernel/lang/cupidc/parser) for files and REPL
commands. Its [bindings](src/kernel/lang/cupidc/bindings) let programs call
the kernel and desktop.
The [kernel assembler commands](src/kernel/lang/assembly) use the
[shared assembler](toolchain/cupidasm). Sprites and desktop icons live in
`src/kernel/gfx/assets`. [Sample images and fonts](src/assets) ship with the OS.
Make stages the build inputs in `build/seed`. The [CupidC object tests](toolchain/tests/cupidc_object)
compile in parallel when you [build the SDK](docs/bootstrap/HOST-BUILDS.md#build-the-sdk).

## Documentation

- [User and developer wiki](wiki/Home.md)
- [Architecture](wiki/Architecture.md)
- [Cupid Toolchain reference](wiki/Cupid-Toolchain-Reference.md)
- [CupidC language reference](wiki/CupidC-Language-Reference.md)
- [CupidASM assembler](wiki/CupidASM-Assembler.md)
- [Bootstrap capabilities and validation](docs/bootstrap/README.md)
- [Freestanding CupidC build and replay](docs/bootstrap/FREESTANDING-COMPILER-ENGINE.md)
- [Source map for the kernel, apps and tools](docs/bootstrap/SOURCE-LAYOUT.md)
- [Active build ownership audit](docs/bootstrap/ACTIVE-SOURCE-AUDIT.md) and [SDK checks](docs/bootstrap/HOST-BUILDS.md#build-the-sdk)
- [Architectural decisions](docs/adr/)
- [Detailed reference and historical checkpoints](docs/README-reference.md)

## License

[GNU General Public License v3.0](LICENSE).
Built in dedication to Terry A. Davis and TempleOS.
