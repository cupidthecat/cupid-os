# Cupid Toolchain reference

CupidC compiles C to i386 ELF objects. CupidASM assembles boot sectors,
flat code and ELF objects. CupidLD links objects into executables or the
kernel. CupidDis inspects the result. CupidObj packages source and assets,
flattens a linked kernel and generates install tables. CupidBuild runs
those tools as a checked build. All six use the shared CTool library.

The normal host build starts with `make -j2 all`. Inside Cupid OS, start
Terminal, change to `/home/project` on a source work disk and run
`exec /disk/b`. [Build and prepare a work disk](Toolchain-Bootstrap)

## CupidC

The preprocessor's lexer, macro expansion, conditional expressions, and
directives live in `toolchain/cupidc/preprocessor`. `cupidc_pp.h` declares
the preprocessing entry point.

The frontend under `toolchain/cupidc/frontend` parses and checks the
program. The IR modules lower the typed result, and the emitter under
`toolchain/cupidc/emitter` writes an i386 object.

The checked host compiler uses logical paths under `--root`. Use
`--freestanding` for code that uses the Cupid OS headers and runtime.
Add `-I` to search quoted and angle includes, `--include-angle` to search
angle includes only, `-include` to force a header, or `-D` and `-U`
to set and clear macros. Select `--gnu`, `--cupid` or `--doom-compat`
only when the source requires those extensions.

CupidC rebuilt from the current source omits unreachable internal
`inline` functions in files without assembly. Calls, function pointers,
and attributes such as `used` keep the definitions they need.

The examples use the checked Linux seeds. On Windows, use the
`bootstrap/seeds/i386-windows` directory and `.exe` names.

```sh
tools="$PWD/bootstrap/seeds/i386-linux"
out=build/toolchain-guide
mkdir -p "$out"
"$tools/cupidc.elf" --root "$PWD" --gnu --freestanding \
  -c /user/examples/hello.cc -o "/$out/hello.o"
```

The shell's `cc /bin/ls.cc` compiles and runs an installed program.
Try `ccc /bin/pwd.cc -o /home/pwd.elf` to save a shell-compiled
executable, then run it with `exec /home/pwd.elf`. While that program
runs, it reserves the same memory used by the shell's JIT. Wait for it
to exit if another CupidC launch reports that the region is busy.
[CupidC commands and language](CupidC-Compiler)

## CupidASM

The source under `toolchain/cupidasm` has separate modules for parsing,
section layout, and writing raw bytes or ELF32 objects.

Use `-f bin` for raw bytes and `-f elf32` for relocatable objects.
The bootloader example emits the full five-sector boot chain.

```sh
"$tools/cupidasm.elf" -f bin src/boot/boot.asm -o "$out/boot.bin"
```

In the guest, `as /demos/hello.asm` assembles and runs a demo.
[CupidASM commands, directives and encodings](CupidASM-Assembler)

## CupidLD

Pass the objects in link order. Standalone i386 programs use `_start`
and base `0x01c00000`. The kernel instead uses `-T link.ld`. Windows
tool seeds use the separate `-m i386pe` mode with explicit imports.

```sh
"$tools/cupidld.elf" -m elf_i386 --text-address 0x01c00000 --entry _start \
  -o "$out/hello.elf" "$out/hello.o"
```

If the linker reports an undefined symbol, inspect the input symbol and
relocation tables with CupidDis. Check the input order and the entry
name. In Cupid OS, run an installed executable with
`exec /home/project/src/user/build/hello.elf`.

## CupidDis

The source under `toolchain/cupiddis` separates raw ranges, validation
and report rendering. It uses the shared decoder under `toolchain/shared/x86`.

Select `--headers`, `--sections`, `--symbols`, `--relocations` or
`--disassemble` as needed. A raw file has no ELF mode or load address.
Supply them explicitly or use the reviewed range map for mixed code
and data. `--require-known` turns an unknown decode into a failed check.

```sh
"$tools/cupiddis.elf" --headers --sections --symbols "$out/hello.elf"
"$tools/cupiddis.elf" --raw --mode 16 --base 0x7c00 "$out/boot.bin"
```

In the guest, `dis /home/project/src/user/build/hello.elf` inspects an
ELF file. [Guest inspection commands](Shell-Commands)

## CupidObj

Wrap an asset in an ELF object so the linker can place its bytes in an
image. `wrap-text` records text bytes for the install table. `flat`
extracts a linked kernel's loadable image. The normal Make recipes also
use CupidObj for ISO fixtures, kernel symbols and the disk template.

```sh
"$tools/cupidobj.elf" wrap-text cupidos-txt/00INDEX.CTXT -o "$out/manual.o"
"$tools/cupiddis.elf" --headers --symbols "$out/manual.o"
```

## CupidBuild

The host driver verifies the selected manifest and seed images, freezes
the inputs, runs the checked tool and validates the result before
publishing. Start with `make -C src/user all` to build three linked programs.
On a work disk, `cd /home/project/src/user` and `exec /disk/b` writes the
three executables under `build`.

Build CupidBuild from source to check an existing hosted SDK. Pass the
absolute repository root and the SDK directory relative to it.

```sh
make -C toolchain build/cupidbuild
toolchain/build/cupidbuild verify-sdk --root "$PWD" \
  --output build/seed/toolchain/build/cupidc-contracts
```

On Windows, use `build/cupidbuild.exe` as the Make target and run
`toolchain/build/cupidbuild.exe`.

The command checks SDK files and source inputs against the SDK manifest.
It checks the Linux seed against `bootstrap/seeds/release.json` and
prints a JSON report on success.

If a build reports changed inputs, finish saving the file and run the
command again. If the output is busy, close the program that has it open.
A failed validation preserves the previous published artifact.
[CupidBuild commands, job formats and disk publication](CupidBuild)

## CTool

CTool is the common library used by the command drivers and guest workers.
It supplies job limits, diagnostic locations, arenas, output buffers
and logical paths. A driver provides file and platform access. To check
the library and the hosted commands together, run
`make -C toolchain test` from the checkout. [Bootstrap verification](Toolchain-Bootstrap)
