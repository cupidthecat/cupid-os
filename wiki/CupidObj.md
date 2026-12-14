# CupidObj

CupidObj packages assets and source text for the linker, extracts a
flat image from a linked ELF, and generates files used by the installer.
CupidBuild invokes it in the checked build.

## Package a manual

Run from the checkout using the checked Linux tools.

```sh
tools="$PWD/bootstrap/seeds/i386-linux"
out=build/toolchain-guide
mkdir -p "$out"
"$tools/cupidobj.elf" wrap-text cupidos-txt/19BUILD.CTXT -o "$out/manual.o"
"$tools/cupiddis.elf" --sections --symbols "$out/manual.o"
"$tools/cupidobj.elf" install-source docs --ctxt cupidos-txt/19BUILD.CTXT \
  -o "$out/docs_programs_gen.cc"
```

`wrap` embeds binary bytes and `wrap-text` adds the byte needed for a
terminated text asset. `wrap-jpeg` is the checked JPEG path. Each
produces an ELF32 object. The generated install table is C source.
Keep a wrapper's identity consistent with the corresponding install
entry so the linker can resolve its symbols.

## Extract a kernel

After a checked OS build, use the linked ELF as input. Write the result
to a separate path to keep the normal release artifact in place.

```sh
"$tools/cupidobj.elf" flat build/seed/kernel/kernel.elf -o "$out/kernel.bin"
```

Use CupidDis to inspect an input ELF before flattening if CupidObj
reports an invalid load layout. The kernel's normal recipe performs
its checks before publishing the raw image.

The normal `make all` build also uses CupidObj to prepare the ISO
fixture, kernel symbol source, disk template, and the program, manual
and demo install tables. [CupidBuild](CupidBuild)
