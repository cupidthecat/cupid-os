# Cupid OS wiki

Cupid OS is a 32-bit x86 operating system with a desktop, shell and live
Cupid C and Cupid ASM development. Programs share the kernel address space
and run in ring 0.

## Start here

- [Getting Started](Getting-Started): dependencies, building and running in QEMU.
- [Real Hardware](Real-Hardware) covers disk preparation for BIOS boot experiments.
- [Architecture](Architecture): boot sequence, memory, processes and the toolchain.

On Ubuntu or Debian:

```sh
sudo apt-get install make python3 qemu-system-x86
make
make run
```

Windows builds the OS and the Windows tools with GNU Make and the checked
Cupid tools. Rebuilding the Linux SDK on Windows also needs WSL.
[Getting Started](Getting-Started) covers setup. Install Python 3 to prepare
the first editable work disk or run the host tests.

## Develop programs

| Guide | Use it for |
| --- | --- |
| [CupidC Compiler](CupidC-Compiler) | JIT/AOT commands and kernel bindings |
| [Cupid C language reference](CupidC-Language-Reference) | Language features and examples |
| [CupidASM Assembler](CupidASM-Assembler) | Assembly, includes and runtime demos |
| [Cupid Toolchain reference](Cupid-Toolchain-Reference) | Compile, assemble, link, inspect and package a file |
| [Rebuild Cupid OS](Rebuild-Cupid-OS) | Build a kernel file, the whole OS or the tools inside Cupid OS |
| [CupidBuild](CupidBuild) | Checked build commands and publication |
| [Toolchain Bootstrap](Toolchain-Bootstrap) | Seeds, staged rebuilds and verification |
| [User Programs](User-Programs) | Source programs and deployment |
| [ELF Programs](ELF-Programs) | External executables and the syscall ABI |

## How the system works

- [Decision guide](Bootstrap-history) groups the original engineering records by topic.
- [Compiler profiles](Compiler-profiles) explains which compiler runs and how arguments cross a call.
- [Guest workers](Guest-workers) and [work disks](Work-disks) cover jobs and carrying edits forward.
- [Runtime behavior](Runtime-behavior) explains saves, program loading and device retries.
- [Release checks](Release-checks) and [build performance](Build-performance) cover verification and reuse.

## Use the system

- [Shell Commands](Shell-Commands), [CupidScript](CupidScript) and [Ed](Ed-Editor).
- [Desktop Environment](Desktop-Environment) and [CupidDoc CTXT](CupidDoc-CTXT).
- [2D graphics](CupidC-2D-Graphics-Library) and [floating point](Floating-Point).
- [Filesystems](Filesystem), [disk setup](Disk-Setup), [ISO9660](ISO9660) and [USB](USB).
- [Networking](Networking), [SMP](SMP), [processes](Process-Management) and [debugging](Debugging).

Cupid OS is released under GPLv3. TempleOS is
reference material and is excluded from Cupid OS builds.
