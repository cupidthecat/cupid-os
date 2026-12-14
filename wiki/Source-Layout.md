# Source layout

Edit sources under `src` and `toolchain`. Make stages the checked names in
`build/seed`. The guest uses the same map to open editable sources in HomeFS.

## Where the code lives

| Directory | Responsibility |
| --- | --- |
| `src/boot` | BIOS entry and second-stage loader. Make exports `boot/boot.bin`. |
| `src/kernel/core`, `cpu`, `scheduler`, `smp`, `mm` | Startup, interrupts, task switches, processor startup and memory. The live scheduler runs in `core/process/process.cc`. |
| `src/kernel/fs` | `block` holds the cache and device layer. `vfs` routes file operations. Each filesystem has its own directory, including both FAT16 and ISO 9660 adapters. |
| `src/kernel/audio`, `gfx`, `gui`, `lang`, `util` | Mixing, drawing, the desktop, in-kernel tools and helpers. |
| `src/kernel/network`, `crypto`, `tls` | Network protocols, cryptography and secure connections. |
| `src/kernel/doom` | OS integration and raster assembly. Imported code stays in `src` with local headers under `src/include_stubs`. |
| `src/drivers` | One directory per device or bus. AC97 lives under `audio/ac97`. USB controllers and devices share `usb`. |
| `src/apps/<app>` | Browser, Paint, Terminal, File Manager, Background Studio, and the editors. Private implementation files live with their app. |
| `src/apps/commands` | Shell commands grouped by files, text, network, system, terminal, audio, graphics, diagnostics, and scripting. |
| `src/apps/demos`, `src/apps/include` | CupidC examples and API headers. `src/apps/legacy` holds archived programs. |
| `src/user`, `demos` | User API, ELF examples and jobs, and assembly examples. |
| `toolchain/<tool>`, `toolchain/shared` | Tool entry points and implementations, common object formats and the ABI. Guest workers live under their owner's `guest` directory. |
| `toolchain/cupidbuild` | `host` owns file transactions, `source` stages inputs, `iso` publishes fixtures and `disk` prepares disk images. |
| `toolchain/hosted` | SDK linking, i386 runtimes and native Windows adapters. |
| `bootstrap/host`, `bootstrap/guest` | Host bootstrap, the guest kernel layout, self-host jobs and work disk publishing. |
| `src/assets/home`, `src/assets/fonts` | Sample images, embedded fonts and the Liberation license. |
| `toolchain/tests`, `tests` | Tool contracts, OS integration checks and fixtures. |
| `tools` | Host checks and packaging scripts. |

The Browser has folders for navigation, document parsing, styles, fonts,
graphics, and JavaScript. Ed and Notepad share the text loader under
`src/apps/editor/shared`. The SSH client keeps its channel implementation
in `src/apps/commands/network/ssh`.

The [source path list](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/bootstrap/host/source-paths.txt) records all
143 app moves. Its first column is the checked build path and its second
column is the checkout path. Host builds stage the first name and the
guest maps it back to the editable source. The
[installed inventory](Installed-Commands) records runtime paths.

## Bundled files

| Edit in the checkout | Name in `build/seed` | Used by |
| --- | --- | --- |
| `src/assets/home/` | Image filenames at the root | The installer puts all four images in `/home`. It uses the same `image.bmp` bytes for `/docs/image.bmp`. |
| `src/assets/fonts/` | `system/fonts/` | CupidObj derives the kernel's `_binary_system_fonts_*` symbols from these paths. |
| `tests/fixtures/iso9660/` | `test_iso/` | CupidBuild assembles `big.bin`, reads `fixtures.manifest` and stages `hello.iso` at the root of the FAT volume. |

The guest source inventory lists the assembly, manifest, script and text
fixtures. The host [extra files](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/bootstrap/host/extra-files.txt)
list supplies the binaries and license. Each file appears in one list.
Work disk preparation uses the map to install both asset directories and
the full fixture tree, including files the kernel build does not read.
See [ISO checks](ISO9660#testing) for the byte comparison.

## Check a source change

Run `python tools/source_layout.py --headers` from the checkout to review
source headers. Run it again with `--moves` to check the path map.
The report uses the Git index and the current build ownership audit.
After changing the build graph, run `make bootstrap-audit` and
`make check-bootstrap-audit`. [Host builds](Host-Builds)
