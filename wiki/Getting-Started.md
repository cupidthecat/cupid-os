# Getting Started

This guide covers building Cupid OS from source and running it in QEMU.

---

## Requirements

| Tool | Purpose |
|------|---------|
| **Checked Cupid toolchain** | The repository carries a verified static i386 Linux seed and a checked native PE32 Windows execution seed. CupidC, CupidASM, CupidObj, CupidLD and CupidDis build and check the binaries. CupidBuild publishes the disk image |
| **Python 3.10 or later** | Package the editable boot disk and run independent tests |
| **GNU Make** | Build system |
| **QEMU** (`qemu-system-i386`) | x86 emulator for testing |
| **WSL** (Windows only) | Run the Linux bootstrap and SDK build. The Windows bootstrap runs directly in PowerShell |
| **mtools** (optional) | Manual FAT16 inspection/copying from Linux hosts |
| **GCC, Clang, and binutils** (optional) | Native development builds and comparison oracles; they do not produce normal OS artifacts |
| **NASM** (optional) | Comparison oracle used by `make nasm-assembly-oracle` when installed |

---

## Install Dependencies

### Ubuntu / Debian
```bash
sudo apt-get install make python3 qemu-system-x86
```

Install native compiler and comparison tools only when you plan to run the
optional oracle targets. The complete `make test` suite includes native
compiler comparisons too:

```bash
sudo apt-get install python3 gcc gcc-multilib clang binutils nasm
```

### Arch Linux
```bash
sudo pacman -S make python qemu-full
```

The optional native oracles also use GCC, binutils, or NASM:

```bash
sudo pacman -S python gcc clang binutils nasm
```

### Native Windows
Install GNU Make, Python and QEMU for the normal build.

```powershell
choco install make python qemu
make
```

To rebuild the Windows toolchain, run `make bootstrap-windows-from-seed`
from PowerShell. The six executables land in
`build/seed/build/bootstrap/checked-windows-seed/stage-four`. The build compares
every object and executable with stage three.

For the Linux SDK, enable WSL with `wsl --install` and install Make in
the Linux distribution. Then run `make -C toolchain` from PowerShell.
See [CupidBuild](CupidBuild) for the build commands and output paths.

Install LLVM only for the explicit native
Toolchain contracts and native Windows comparison targets:

```powershell
choco install llvm
```

QEMU starts with host audio off on Windows. To hear sound with an SDL-enabled
QEMU build, run this in PowerShell:

```powershell
$env:SDL_AUDIODRIVER = 'wasapi'
make QEMU_AUDIODEV=sdl,id=speaker run
```

### WSL (Windows Subsystem for Linux)
When you build inside WSL, install the Linux requirements there. QEMU in WSL
needs WSLg or an X server such as VcXsrv. For audio through WSLg, use
`make QEMU_AUDIODEV=pa,id=speaker run`. If playback is silent, use
`timeout 5 pactl info` from the same distribution to check the WSLg audio
server. On Ubuntu and Debian, `pactl` comes from `pulseaudio-utils`.

### Freedoom audio in QEMU

Add `WAD_SRCS=third_party/freedoom/0.13.0/freedoom1.wad` to the host's
Make launch command each time you run Freedoom. Once the guest boots,
open Terminal and run `doom -warp 1 1`.

`make run` and `make run-log` start four vCPUs and attach two AdLib chips.
AdLib plays the music. AC97 plays gunfire and other sound effects. Both
use the host audio backend selected above.

- If everything is silent, run `audiotest sine` in Cupid OS. Check the
  guest volume and the host QEMU audio backend if you hear no tone.
- If effects play but music is silent, check Doom's music volume. Start
  QEMU with `make run-log` and look for `using AdLib OPL2` in `debug.log`.
  Add `QEMU_MUSIC_DEVICE=` to the host Make command to try the software
  OPL3 fallback. It can be slower under emulation.
- To check audio without a live backend, set
  `QEMU_AUDIODEV=wav,id=speaker,path=freedoom.wav` on the host Make command
  and play the recording after QEMU exits.

---

## Building

```bash
git clone --branch bootstrap/cupid-self-hosting https://github.com/cupidthecat/cupid-os.git
cd cupid-os
make
```

This produces:

- `boot/boot.bin`: 2,560-byte image with a 512-byte stage 1 and 2 KiB stage 2
- `build/seed/kernel/kernel.bin`: flat binary kernel
- `cupidos.img` is the 384 MiB editable disk. It installs sources under `/home/project` and the six native toolchain programs under `/disk/tools`. CupidBuild also runs from `/disk/b`.

### Rebuild after an edit

Run `make -j8 incremental` from the same checkout with GNU Make 4.2 or
newer. The first run builds the OS and records the objects. On later runs
CupidBuild checks the source and object bytes before reusing an object.
Headers share one profile, so editing a header triggers a larger rebuild.

Use `make run` to boot the editable disk. Open Terminal with `Ctrl+Alt+T`.
Change to `/home/project/src/user` and enter `exec /disk/b` to rebuild
the user examples. Run the same command in `/home/project` to build the OS
or in `/home/project/bootstrap/guest/selfhost` to rebuild all six tools.

### Test the toolchain

Run `make -C toolchain -j4 test` from the repository root. Make checks
the SDK first, then runs up to four test groups at a time. Use `-j1` to
keep their output in order. Run `make test` for the repository test suite.

### Choose HDD Size

```bash
make HDD_MB=100
make HDD_MB=200
```

Default is `HDD_MB=200`.

### Build Targets

| Target | Description |
|--------|-------------|
| `make` | Build the OS image |
| `make incremental` | Check and reuse compiled objects and embedded files |
| `make clean` | Remove build artifacts (keeps `cupidos.img`) |
| `make clean-image` | Remove only `cupidos.img` |
| `make distclean` | Remove build artifacts + `cupidos.img` |
| `make run` | Build and run in QEMU (serial to stdout) |
| `make run-log` | Build and run with serial output saved to `debug.log` |
| `make run-headless` | Boot the standard image into the serial shell |
| `make run-usb` | Boot with UHCI/EHCI and a FAT16 USB mass-storage image |
| `make run-net` | Boot with RTL8139 networking and host port 8080 forwarded to guest port 80 |
| `make run-ssh` | Boot with RTL8139 networking and host port 2222 forwarded to guest port 22 |
| `make test-net` | Check networking over the serial shell with RTL8139 and E1000 |
| `make stage-wads` | Publish the disk with the selected WADs in `/disk/wads/` |
| `make sync-demos` | Stage local `demos/*.asm` into `/home/demos` in `cupidos.img` |

---

## Running in QEMU

### Basic Boot
```bash
make run
```
Boots into the graphical desktop from HDD (`-boot c -hda cupidos.img`).
Serial output appears in your terminal.

### Serial Shell

```bash
make run-headless
```

The same disk opens its shell on COM1 when QEMU supplies the headless
firmware option. `make headless-image` builds that disk for use with a
custom QEMU command. Add these options to that command.

```sh
-display none -serial stdio -fw_cfg name=opt/com.github.cupidthecat.cupidos/headless,string=1
```

`make test-net` boots with a temporary disk overlay so guest writes during
the test leave the source disk intact.

### Serial Logging
```bash
make run-log
```
All serial output (debug logs, kernel messages) saved to `debug.log`.

### Networking and SSH Server

```bash
make run-ssh
```

Inside CupidOS, run `sshd`. From the host:

```bash
ssh -p 2222 root@127.0.0.1
```

The default login is `root` / `cupid`; change it in the guest with
`sshd passwd <new-password>`.

---

## HDD Image Notes

The default `cupidos.img` contains the following components.

- MBR boot sector + Stage 2 + kernel area
- FAT16 partition mounted as `/disk`
- persistent `/home` data stored in `HOMEFS.SYS` on FAT16

By default, FAT starts at LBA 20480 (offset `10485760` bytes).

The build does not use a separate `test-disk.img`.

---

## Copy Host Files Into the Disk Image

Use the portable host helper against the FAT partition inside `cupidos.img`:

```bash
# Copy the sample bitmap to /disk/image.bmp
python3 tools/hostbuild.py stage --image cupidos.img --fat-start-lba 20480 src/assets/home/image.bmp:/image.bmp
```

On Windows, use `python` instead of `python3`.

If you prefer `mtools`, use the FAT byte offset:

```bash
mcopy -o -i cupidos.img@@10485760 src/assets/home/image.bmp ::/image.bmp

# Verify the FAT root (visible in CupidOS as /disk)
mdir -i cupidos.img@@10485760 ::/
```

If `FAT_START_LBA` changes, recompute offset:
`offset_bytes = FAT_START_LBA * 512`.

---

## First Boot

When cupid-os boots, you'll see:

1. **Bootloader** - Loads kernel from HDD LBA sectors to 0x100000, switches to protected mode
2. **Kernel init** - IDT, PIC, PIT, keyboard, memory, paging, serial
3. **Desktop** - VBE 640x480 32bpp graphical desktop with pastel theme

### Live Docs

CupidOS includes a TempleOS-inspired set of DolDoc-like manuals in the OS.

Open **Notepad**, browse to `/docs/00INDEX.ctxt`, and press `F2` to switch
between raw source and rendered view.

In rendered view, `.ctxt` manuals can contain:
- runnable CupidC code blocks
- clickable `open:`, `shell:`, and `repl:` links
- buttons, tree widgets, and inline BMP sprites

The shipped manuals also embed `/docs/image.bmp`, which is used by the DolDoc
examples and widget demos.

### Exploring the Shell

Click the **Terminal** icon on the desktop (or use `make run-headless`). You'll see:

```
cupid-os shell
> help
```

Try these commands to get started:
```
help              # List all commands
sysinfo           # System information
ls                # List files in the current directory
ls /docs          # List embedded manuals
ls /disk          # List the FAT16 disk mount
ls /home          # List persistent homefs
ed hello.cup      # Create a script with the editor
cupid hello.cup   # Run your script
browser http://example.com/
ssh user@host
telnet telehack.com
```

---

## Source formatting

Source-based tests compare C tokens while keeping identifiers, operators,
literal contents and operation ordering exact. Mutation tests require a real,
unique code target; a formatting change cannot turn a negative test into a
silent no-op. Run their focused checks with:

```bash
python -B -m unittest tests.test_c_source_spelling tests.test_user_syscall_abi
```

Hosted fixture checks use the checked i386 Linux ABI headers. The kernel-header
sweep keeps its own include profile and checks conflicting definitions.
When changing formatting, compare the source and emitted objects before
updating their byte locks.

The current qualified tools pass ordinary and long-path SDK publication and
cold OS/user builds on Linux and Windows. Both hosts produce identical objects
and disk images, and private `ls` and ISO boots pass. This validation uses a
private seed projection; complete repository acceptance and installed seed
adoption remain open.

The original kernel and Doom compiler checks also pass after their formatted
source and object locks are verified. Doom gameplay, music quality and guest
self-hosting still need separate runtime acceptance.

Use the repository's `.clang-format` for Cupid C source:

```sh
clang-format -i path/to/file.cc
clang-format --dry-run --Werror path/to/file.cc
```

## Editing the wiki

Edit the Markdown pages, sidebar and images in `wiki/`. Pushing changes to
`bootstrap/cupid-self-hosting` runs **Publish wiki**, which copies the tracked
files into the GitHub wiki and commits any changes. Pages edited only on the
website remain there unless the same path is tracked in `wiki/`.

To remove or rename a tracked page, make that change in the repository. The
workflow removes paths deleted by the push and publishes the current files.
It leaves other wiki pages alone. Check the workflow run after pushing; a failed
run can be rerun from the repository's Actions page.

Publication checks required pages, filenames and local Markdown link targets
before committing. Use full GitHub repository URLs for files outside the wiki.
The workflow uses `GITHUB_TOKEN` with `contents: write`; it needs no extra secret.
It records the published file list so a later run also removes pages left by
a failed or skipped push. A validation or push failure leaves the published
wiki at its preceding commit.

For local validation, clone the published wiki beside the source repository,
stage your wiki edits, then run:

```sh
python3 tools/sync_wiki.py --source . --destination ../cupid-os.wiki --check
```

The check reads the destination without changing it. To check removals before
the first publication, add `--before` with the full commit hash from before
those edits. After a failure, fix the reported files and push again, or rerun
the failed Actions job once its cause is resolved.

## Next Steps

- **[Shell Commands](Shell-Commands)** - Full command reference
- **[CupidScript](CupidScript)** - Write and run scripts
- **[Ed Editor](Ed-Editor)** - Create and edit files
- **[Disk Setup](Disk-Setup)** - Work with the FAT16 partition inside `cupidos.img`
- **[Desktop Environment](Desktop-Environment)** - Using the GUI
