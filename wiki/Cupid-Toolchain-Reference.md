# Cupid Toolchain reference

CupidC compiles C to i386 ELF objects. CupidASM can write the same
object format or emit raw bytes for the bootloader. CupidLD combines
objects into executables. CupidDis lets you inspect objects and
images at each step. CupidObj packages assets and flattens the linked
kernel. CupidBuild runs the checked jobs. All six use CTool for shared
interfaces and diagnostics.

| Tool | Reference |
| --- | --- |
| CupidC | [CupidC Compiler](CupidC-Compiler) and [language reference](CupidC-Language-Reference) |
| CupidASM | [CupidASM Assembler](CupidASM-Assembler) |
| CupidLD | [Link ELF and PE images](CupidLD) |
| CupidDis | [Inspect objects and raw code](CupidDis) |
| CupidObj | [Package assets and create build inputs](CupidObj) |
| CupidBuild | [Build, verify, and publish](CupidBuild) |
| CTool | [Shared job API and limits](CTool) |

## Compile, link and inspect a program

Run from the repository checkout on Linux or WSL. The example uses
the checked Linux seeds. The output directory is separate from the OS
build.

```sh
tools="$PWD/bootstrap/seeds/i386-linux"
out=build/toolchain-guide
mkdir -p "$out"
"$tools/cupidc.elf" --root "$PWD" --gnu --freestanding \
  -c /src/user/examples/hello.cc -o "/$out/hello.o"
"$tools/cupiddis.elf" --symbols --relocations "$out/hello.o"
"$tools/cupidld.elf" -m elf_i386 --text-address 0x01c00000 --entry _start \
  -o "$out/hello.elf" "$out/hello.o"
"$tools/cupiddis.elf" --headers --sections --disassemble "$out/hello.elf"
```

CupidC interprets the source and output as logical paths under
`--root`. Its preprocessing options include `-I` for quoted and angle
includes, `--include-angle` for angle includes alone, and `-include` for
a forced header. Use `-D` and `-U` to set and clear macros.

CupidASM supplies ELF32 objects to the linker from assembly sources.
For example, assemble the kernel's interrupt stubs and inspect the
relocations.

```sh
"$tools/cupidasm.elf" -f elf32 src/kernel/cpu/isr.asm -o "$out/isr.o"
"$tools/cupiddis.elf" --sections --relocations "$out/isr.o"
```

The host user build runs the checked jobs for all three bundled ELF
examples with `make -C src/user all`. On Windows, the checked command
line tools are in `bootstrap/seeds/i386-windows` with `.exe` names.

## Run the native tools in Cupid OS

The editable disk includes six ELF programs. Launch them from Terminal
with `exec` after writing the job.

| Tool | Program path | Job |
| --- | --- | --- |
| CupidASM | `/disk/tools/cupidasm.elf` | `/home/cupidasm.job` |
| CupidBuild | `/disk/tools/cupidbld.elf` | `cupidbuild.job` in the current directory or `/home/cupidbuild.job` |
| CupidC | `/disk/tools/cupidc.elf` | `/home/cupidc.job` |
| CupidDis | `/disk/tools/cupiddis.elf` | `/home/cupiddis.job` |
| CupidLD | `/disk/tools/cupidld.elf` | `/home/cupidld.job` |
| CupidObj | `/disk/tools/cupidobj.elf` | `/home/cupidobj.job` |

Open `/home/project/bootstrap/guest/TOOLS.CTXT` in Notepad for job
formats and examples. Wait for each program to finish before launching
another. The tools share one execution area.

### Run CupidBuild

Open Terminal with Ctrl+Alt+T on the default work disk and run the user
project.

```text
cd /home/project/src/user
exec /disk/b
exec /home/project/src/user/build/hello.elf
dis /home/project/src/user/build/hello.elf
```

For shell compilation and assembly, try `cc /bin/ls.cc` and
`as /demos/hello.asm`. Use `ccc /bin/pwd.cc -o /home/pwd.elf` to save
a shell-compiled executable. Saved CupidC programs and the REPL
have separate regions. A saved program can call the REPL. A second
load in the same leased region has to wait for cleanup.
[ELF memory model](ELF-Programs#memory-model)

In Notepad, press Ctrl+O, go to `/docs`, and open `19BUILD.ctxt`.
[Build the kernel and tools inside Cupid OS](Rebuild-Cupid-OS)
