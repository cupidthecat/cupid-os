# Bootstrap history

CupidASM took ownership of boot and kernel assembly. CupidC took over
the kernel, drivers, Doom and the user examples. CupidObj and CupidLD
replaced host object packaging and linking. CupidDis checks the machine
code before image publication. CupidBuild now coordinates the checked
host and guest build steps.

The hosted Linux and Windows SDKs reached a fixed point. The guest also
rebuilt all six tools, produced a matching release disk and reproduced
its editable work disk byte for byte. [Toolchain bootstrap](Toolchain-Bootstrap)

## Architecture and evidence

| Topic | Audience | Current reference | Original records |
| --- | --- | --- | --- |
| Compiler profiles, language, floating point and ABI | Program authors and compiler developers | [CupidC](CupidC-Compiler), [Language reference](CupidC-Language-Reference), [ELF programs](ELF-Programs) | [Decisions](https://github.com/cupidthecat/cupid-os/tree/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/adr) |
| x86 encoding, assembly, relocation and inspection | Assembly authors and tool developers | [CupidASM](CupidASM-Assembler), [CupidLD](CupidLD), [CupidDis](CupidDis), [CupidObj](CupidObj) | [Capability and ownership records](https://github.com/cupidthecat/cupid-os/tree/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap) |
| Seed custody, source capture, SDK and disk publication | Build and release developers | [CTool](CTool), [CupidBuild](CupidBuild), [Host builds](Host-Builds) | [Bootstrap decisions and evidence](https://github.com/cupidthecat/cupid-os/tree/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap) |
| Boot, filesystem, desktop and devices | Users and kernel developers | [Architecture](Architecture), [Filesystem](Filesystem), [USB](USB), [SMP](SMP) | [Former project reference](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/README-reference.md) |
| Guest replay, runtime limits and troubleshooting | Users and testers | [Rebuild Cupid OS](Rebuild-Cupid-OS), [Debugging](Debugging), [Doom runtime](Doom-Runtime) | [Replay log](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/docs/bootstrap/LOG.md) |

The original [CupidC CTXT guide](https://github.com/cupidthecat/cupid-os/blob/5f1e42a210ac0d6fc4e92fde9e0f5454b0c0d12a/cupidos-txt/04CUPIDC.CTXT)
keeps the detailed compiler and host bootstrap examples. The installed
guide covers using the shell compiler, and the build manual covers
building tools and disks.

Use the current guides for commands. The linked revision preserves old
paths, measurements, failed approaches and decisions.
