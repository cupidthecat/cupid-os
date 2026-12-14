# CupidDis

CupidDis reports headers, sections, symbols, relocations, and decoded
x86 instructions. It reads i386 ELF objects and executables, PE32
images, and raw bytes. For PE images, `--imports` lists imported
symbols.

## Inspect an object or executable

Build the example in the [toolchain walkthrough](Cupid-Toolchain-Reference#compile-link-and-inspect-a-program).
From the checkout, inspect the object before linking and the image
afterward.

```sh
tools="$PWD/bootstrap/seeds/i386-linux"
out=build/toolchain-guide
"$tools/cupiddis.elf" --symbols --relocations "$out/hello.o"
"$tools/cupiddis.elf" --headers --sections --disassemble "$out/hello.elf"
"$tools/cupiddis.elf" --headers --imports bootstrap/seeds/i386-windows/cupidc.exe
```

Use `--all` for the complete report or `--nm` for a symbol listing.
Use `--require-known` to fail on an unknown decode. Add
`--require-code-anchors` when checking the entry points and function
starts in an object or linked image. The checked build selects those
options in its validation recipe.

## Inspect raw bytes

Supply the starting CPU mode and load address for a raw file. For a
mixed-mode boot chain, have CupidASM write a range map so CupidDis
can distinguish 16-bit code, 32-bit code, and data.

```sh
"$tools/cupidasm.elf" -f bin --map "$out/boot.map" src/boot/boot.asm -o "$out/boot.bin"
"$tools/cupiddis.elf" --raw --range-map "$out/boot.map" "$out/boot.bin"
```

If output loses sync at a mode switch or data table, check the map
or mode and range arguments before treating it as an instruction
encoder error. For a raw file with a known start and no map, pass
`--raw --mode 16 --base 0x7c00` for a BIOS boot entry, or select the
mode and load address for your file.

In Cupid OS, run `dis /home/project/src/user/build/hello.elf` after
building the user project. [Shell Commands](Shell-Commands)

## Inspect a saved image in Terminal

Boot source on an editable disk mixes code and data. Save the map with
the image and let the map supply the origin and mode changes.

```text
as -f bin --map /home/boot.map -o /home/boot.bin /home/project/src/boot/boot.asm
dis --raw --range-map /home/boot.map --require-known /home/boot.bin
```

For a file that stays in one mode, replace the map option with
`--mode 16 --base 0x7c00` or the correct mode and origin for that file.
Use one form per command. Both v1 and v2 maps need the correct image
size. Mapped data appears as `db` rows.

The shell's `--require-known` rejects unknown, invalid or truncated
instructions. The hosted [code checks](Checking-machine-code) also
cover branch destinations and agreement with source edges when the
corresponding policies are selected.
