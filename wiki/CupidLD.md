# CupidLD

CupidLD links ordered ELF32 relocatable objects into an i386 executable.
Use a fixed text address for a standalone Cupid OS program. Use a
linker script for the kernel. The separate i386 PE mode builds Windows
executables from the same kind of input objects.

## Link a Cupid OS program

Build `hello.o` with the [toolchain walkthrough](Cupid-Toolchain-Reference#compile-link-and-inspect-a-program).
From the checkout, link it with the checked Linux tools.

```sh
tools="$PWD/bootstrap/seeds/i386-linux"
out=build/toolchain-guide
"$tools/cupidld.elf" -m elf_i386 --text-address 0x01c00000 --entry _start \
  -o "$out/hello.elf" "$out/hello.o"
"$tools/cupiddis.elf" --headers --sections --relocations "$out/hello.elf"
```

The normal user build uses the same base address and entry symbol. In
Cupid OS, `exec /home/project/src/user/build/hello.elf` runs the example
after the user project has built it. [ELF Programs](ELF-Programs)

For a kernel link, run `make -C build/seed kernel/kernel.elf` after
`make seed-tree`. The checked recipe supplies `-T link.ld`, orders the
objects, and generates the kernel symbol table between its two links.

## Link a Windows program

Use `-m i386pe` and declare each import as `--import IAT_SYMBOL=LIBRARY:PROCEDURE`.
This example writes a PE32 executable that exits with status zero. Run the
build commands from the checkout on Linux or WSL using the same `tools` and
`out` paths as above.

```sh
mkdir -p "$out"
cat > "$out/exit.asm" <<'ASM'
BITS 32
extern __imp_ExitProcess
global _start
section .text
_start:
    push 0
    call dword [__imp_ExitProcess]
ASM
"$tools/cupidasm.elf" -f elf32 "$out/exit.asm" -o "$out/exit.o"
"$tools/cupidld.elf" -m i386pe --text-address 0x00401000 --entry _start \
  --import __imp_ExitProcess=KERNEL32.dll:ExitProcess \
  -o "$out/exit.exe" "$out/exit.o"
"$tools/cupiddis.elf" --headers --imports "$out/exit.exe"
```

The indirect call uses the Import Address Table slot. Run `exit.exe` from a
local drive on Windows. [Windows rebuild commands](CupidBuild#rebuild-the-host-tools)

## Diagnose a link

- For an unresolved symbol, inspect the inputs with
  `cupiddis --symbols --relocations`. Find the object that defines it and
  check its spelling and the link inputs.
- For a missing entry point, check that the defining object exports
  `_start` or the symbol named by `--entry` or the script.
- For a section or relocation error, inspect the input object as well
  as the final image. An i386 input can still carry an unsupported
  relocation or a section the script does not place.
