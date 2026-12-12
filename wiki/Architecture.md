# Architecture

cupid-os is a monolithic, single-address-space, ring-0 operating system for 32-bit x86. The kernel, drivers, shell, and applications all run in the same flat memory space with full hardware access.

Checked Cupid tools compile and link the operating system. CupidBuild verifies
the toolchain, checks the inputs and publishes the kernel and disk image.
On the host, `toolchain/cupidbuild/observed_file.cc` hashes the files the
build reads. The incremental build uses `object_receipt.cc` in the same
directory to check saved kernel objects.

For the build commands and seed release process, see [Toolchain Bootstrap](Toolchain-Bootstrap).

---

## Boot Sequence

```
BIOS loads boot.asm at 0x7C00 (real mode, 16-bit)
    │
    ├── Initialize the data segment and the stack at 0x9000
    ├── Save the BIOS drive number and load stage 2 at 0x7E00
    ├── Read kernel chunks through the 0x10000 real-mode bounce buffer
    ├── Copy each chunk to its final 0x00100000+ address with unreal mode
    ├── Set 640x480x32bpp via Bochs VBE I/O ports (0x01CE/0x01CF)
    ├── Read VBE LFB address from PCI BAR0 -> store at 0x0500
    ├── Set up GDT (flat model: code + data segments)
    ├── Switch to protected mode (CR0 bit 0)
    └── Far jump to kernel entry at 0x00100000
            │
            ├── idt_init()          - Interrupt Descriptor Table
            ├── pic_init()          - PIC remapping (IRQ0->32, IRQ8->40)
            ├── irq_init()          - IRQ handler registration
            ├── pmm_init()          - Physical memory manager
            ├── paging_init()       - Identity-mapped 4KB pages (512MB)
            │                         + maps VBE LFB region from 0x0500
            ├── heap_init()         - Kernel heap (256MB initial arena) with canaries
            ├── keyboard_init()     - PS/2 keyboard (IRQ1)
            ├── pit_init()          - PIT at 200Hz (IRQ0)
            ├── serial_init()       - COM1 at 115200 baud
            ├── rtc_init()          - CMOS Real-Time Clock
            ├── fat16_init()        - FAT16 filesystem + block cache
            ├── fs_init()           - In-memory filesystem
            ├── vfs_init()          - Virtual File System
            │   ├── Register ramfs, devfs, fat16 filesystem types
            │   ├── Mount ramfs at /
            │   ├── Create /bin, /tmp, /home directories
            │   ├── Mount devfs at /dev (null, zero, random, serial)
            │   ├── Mount fat16 at /disk (ATA disk)
            │   ├── Mount persistent homefs at /home
            │   └── Pre-populate /LICENSE.txt, /MOTD.txt
            ├── process_init()      - Process table, idle process (PID 1)
            ├── Register desktop as PID 2
            ├── vga_init_vbe()      - Init 640x480 32bpp framebuffer
            ├── mouse_init()        - PS/2 mouse (IRQ12)
            └── desktop_run()       - Main event loop
```

The promoted CupidBuild seed owns the checked transactions for the 2,560-byte
boot image and 4,096-byte SMP trampoline. CupidASM writes each private image
and its typed v2 range map. CupidDis requires known instructions, local
targets, and source-resolved edges before publication. The boot map contains
nine local relative, two local far, and one external far edge. The trampoline
map contains four local relative, one local far, and one indirect unprovable
edge. A failed check preserves the previous image, and the map stays private.
ADR 0305 records raw local-target adoption, ADR 0340 records source-resolved
edges, ADR 0356 records seed carriage, and ADR 0357 records direct publication
ownership.

The public in-kernel raw adapter accepts fixed 16-bit code, fixed 32-bit code,
or the same typed code16, code32, and data range records used by the shared
inspector. A caller may require complete known-instruction coverage. CupidDis
then checks its typed summary and returns before printing a listing if selected
code is unknown, invalid, or truncated. The older JIT adapter remains
permissive fixed-32. ADR 0334 records this boundary.

Checked CupidDis can also validate static ELF code anchors. Its explicit
policy checks the kernel entry and every defined function symbol against
decoded starts in file-backed executable load regions. It reports an address
outside code separately from an address in the middle of an instruction. The
normal two-ELF kernel transaction selects this policy together with linked
local-target validation. ADR 0320 records the rule, and ADR 0323 records its
promotion and adoption.

---

## Memory Layout

```
0x00000000 ┌──────────────────────────┐
           │ Low BIOS/boot data       │ IVT, BDA, boot scratch
0x000A0000 ├──────────────────────────┤
           │ VGA/BIOS hole            │ reserved
0x00100000 ├──────────────────────────┤
           │ Kernel image             │ .text/.rodata/.data/.bss
           │                          │ extends to linker _kernel_end
0x00F00000 ├──────────────────────────┤
           │ Kernel stack             │ 2MB, grows down
0x01100000 ├──────────────────────────┤
           │ CupidC JIT/AOT           │ 1MB code + 8MB data
0x01A00000 ├──────────────────────────┤
           │ CupidASM JIT/AOT         │ 1MB code + 1MB data
0x01C00000 ├──────────────────────────┤
           │ External ELF arena       │ 2MB, permanent reservation/exclusive lease
0x01E00000 ├──────────────────────────┤
           │ Heap/pages/process stacks│ PMM + kmalloc arena
0x20000000 ├──────────────────────────┤
           │ End of managed memory    │ 512MB total
           └──────────────────────────┘
           ·
           · (unmapped gap)
           ·
0xFD000000 ┌──────────────────────────┐
           │ VBE Linear Framebuffer   │ ← 640x480x4 = 1.2MB
           │ (identity-mapped by      │   PCI BAR0, QEMU default
           │  paging_init)            │
0xFD140000 └──────────────────────────┘
```

---

## Source-tree layout

The bootloader lives in `src/boot`. The kernel uses assembly under
`src/kernel` for interrupt entry, context switches, processor startup
and Doom drawing. The running scheduler lives in `kernel/core/process.cc`.
Bundled programs live in `src/apps/bin`. The browser includes its
components from `src/apps/bin/browser`. At boot the kernel installs
these files under `/bin`. Directories named `legacy` hold earlier implementations.

The kernel compiler searches the following subsystem directories for
headers. Most files can use a bare name such as `#include "process.h"`.

```
kernel/
├── audio/      AC97 driver, mixer, OPL3, MIDI/MUS
├── core/       kmain, panic, process, scheduler, syscall,
│               app_launch, types, debug, ports, string
├── cpu/        IDT, IRQ, PIC, FPU, libm, math, simd, ksyms
├── crypto/     AES, ChaCha20, SHA, HMAC, HKDF, RSA, x25519,
│               P-256, ECDSA, ASN.1, X.509, csprng
├── doom/       vendored doomgeneric + dglibc shim
├── fs/         VFS, FAT16, ISO9660, ramfs, devfs, homefs,
│               loopdev, blockcache, blockdev
├── gfx/        gfx2d, BMP/PNG/JPEG, font, graphics
├── gui/        gui widgets, desktop, ed, terminal_app,
│               ANSI, clipboard, ui
├── lang/       CupidC compiler, CupidASM, CupidScript, shell,
│               exec, godspeak, dis
├── mm/         memory, paging, swap, swap_disk
├── network/    ARP, IP, ICMP, UDP, TCP, DHCP, DNS, sockets,
│               net_if
├── smp/        SMP, MP tables, LAPIC, IOAPIC, BKL, per-CPU,
│               ACPI
├── tls/        TLS 1.2 / 1.3 record + handshake + CA bundle
├── usb/        USB core, UHCI, EHCI, HID, hub, MSC
└── util/       calendar, generated *_programs_gen.cc

drivers/        ATA, keyboard, mouse, PIT, RTC, serial, speaker,
                timer, VGA, PCI, RTL8139, E1000
```

Guest workers live under `toolchain/<tool>/guest`. Look in
`toolchain/tests/<tool>` for standalone fixtures and `toolchain/tests/hosted`
for runtime checks. Native Windows comparison builds use the UTF-8 adapters
in `toolchain/hosted/native-windows`. The checked 32-bit Windows runtime
lives in `toolchain/hosted/i386-windows`.

The [source map](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/SOURCE-LAYOUT.md)
lists the directories for each subsystem.

The [active build audit](https://github.com/cupidthecat/cupid-os/blob/bootstrap/cupid-self-hosting/docs/bootstrap/ACTIVE-SOURCE-AUDIT.md)
lists the current source inputs and the tools that own each build step.
The [earlier architecture notes](https://github.com/cupidthecat/cupid-os/blob/d59f5498f97673b2f3b1bb3970d81bb0be663f8b/wiki/Architecture.md)
preserve the older compiler and seed checkpoints.

The module dependencies run from top to bottom and contain no cycles:

```
gui      → gfx, lang, fs, mm, core
lang     → fs, mm, core, cpu
fs       → mm, core, drivers (ATA), crypto (csprng for /dev/random)
network  → core, drivers (NICs)
tls      → network, crypto, core
audio    → drivers (PCI), core
crypto   → core (types, string only)
smp      → core, cpu, mm, drivers (PIC, PIT)
mm       → core, cpu
cpu      → core
drivers  → core
core     → (nothing)
```

---

## Component Architecture

### Kernel Core
| Component | Files | Purpose |
|-----------|-------|---------|
| Kernel entry | `kernel/core/kernel.cc`, `kernel/core/kernel.h` | Fixed stack, linked BSS clear, non-returning entry handoff, VGA, initialization, and main print functions |
| IDT | `idt.cc/h` | Interrupt descriptor table setup |
| ISR/IRQ | `src/kernel/cpu/isr.asm`, `irq.cc/h` | Interrupt/exception dispatching |
| PIC | `pic.cc/h` | Programmable interrupt controller |
| Memory | `memory.cc/h`, `paging.cc` | PMM, heap, paging, canaries, leak detection |
| VFS | `vfs.cc/h` | Virtual filesystem, mount table, path resolution |
| Panic | `panic.cc/h`, `assert.h` | Crash handler, assertions |
| Strings | `string.cc/h` | `strlen`, `strcmp`, `memcpy`, `memset` |
| Math | `math.cc/h` | 64-bit division, `itoa`, hex printing |

### Drivers
| Driver | Files | IRQ | Purpose |
|--------|-------|-----|---------|
| Keyboard | `keyboard.cc/h` | IRQ1 | PS/2 input with modifiers |
| Mouse | `mouse.cc/h` | IRQ12 | PS/2 mouse with cursor |
| Timer | `timer.cc/h`, `pit.cc/h` | IRQ0 | 200Hz PIT, uptime, sleep |
| VGA | `vga.cc/h` | - | VBE 640x480 32bpp, double buffering |
| ATA | `ata.cc/h` | - | PIO disk read/write |
| Serial | `serial.cc/h` | - | COM1 logging |
| Speaker | `speaker.cc/h` | - | PC speaker tones |
| RTC | `rtc.cc/h` | - | CMOS real-time clock |

### Subsystems
| Subsystem | Files | Purpose |
|-----------|-------|---------|
| Shell | `shell.cc/h` | interactive shell with CWD, REPL fallback, completion, pipes/redirects |
| CupidScript | `cupidscript*.cc/h` | Bash-like scripting language |
| Ed Editor | `ed.cc/h` | Unix ed(1) line editor |
| VFS | `vfs.cc/h` | Virtual File System with mount table and path resolution |
| RamFS | `ramfs.cc/h` | In-memory filesystem (root, /bin, /tmp) |
| DevFS | `devfs.cc/h` | Device filesystem (/dev/null, zero, random, serial) |
| FAT16 VFS | `fat16_vfs.cc/h` | FAT16 VFS wrapper for /disk |
| homefs | `homefs.cc/h` | persistent `/home` image stored in `/disk/HOMEFS.SYS` |
| FAT16 | `fat16.cc/h`, `blockdev.cc/h`, `blockcache.cc/h` | FAT16 driver with block cache |
| In-Memory FS | `fs.cc/h` | Legacy read-only system file table |
| Exec | `exec.cc/h` | CUPD program loader |
| Process Mgr | `process.cc/h`, `src/kernel/scheduler/context_switch.asm` | Scheduler, context switching |
| GUI | `gui.cc/h`, `desktop.cc/h`, `graphics.cc/h`, `font_8x8.cc/h` | Window manager, desktop |
| Terminal | `terminal_app.cc/h` | GUI terminal application |
| Notepad | `src/apps/bin/notepad.cc` | Text editor application (VFS file dialog) |
| Clipboard | `clipboard.cc/h` | System clipboard |
| Calendar | `calendar.cc/h` | Calendar math, time/date formatting, popup state |

---

## Interrupt Map

| IRQ | Vector | Handler | Purpose |
|-----|--------|---------|---------|
| IRQ0 | 32 | `timer_callback` | PIT timer tick (200Hz), scheduler flag |
| IRQ1 | 33 | `keyboard_handler` | PS/2 keyboard input |
| IRQ12 | 44 | `mouse_handler` | PS/2 mouse input |
| - | 0 | `division_error` | Divide by zero exception |
| - | 6 | `invalid_opcode` | Invalid opcode exception |
| - | 13 | `general_protection` | GPF |
| - | 14 | `page_fault` | Page fault (with CR2 reporting) |

---

## Execution Model

IRQ0 sets a flag. The desktop and idle loops call `kernel_check_reschedule`
when they can safely switch stacks. A task can also yield directly.

In `kernel/core/process.cc`, `schedule_locked` scans the process table
in round-robin order. It skips tasks still running on another CPU.
Each secondary CPU keeps its own idle context.

`src/kernel/scheduler/context_switch.asm` saves the registers, stack
pointer and floating-point state. It releases the kernel lock after
switching stacks. New tasks enter a trampoline. Resumed tasks return
to their suspended caller.

---

## CupidScript Execution Pipeline

```
.cup file on disk
      │
      ▼
┌──────────────┐     ┌──────────────┐     ┌──────────────┐
│    Lexer     │ ──▶│    Parser    │ ──▶│  Interpreter │
│ (tokenize)   │     │ (build AST)  │     │ (execute AST)│
└──────────────┘     └──────────────┘     └──────┬───────┘
                                                 │
                           ┌─────────────────────┤
                           ▼                     ▼
                    ┌──────────────┐     ┌──────────────┐
                    │   Runtime    │     │    Shell     │
                    │ (variables,  │     │ (execute_    │
                    │  functions)  │     │  command())  │
                    └──────────────┘     └──────────────┘
```

---

## See Also

- [Getting Started](Getting-Started) - Build and run
- [Process Management](Process-Management) - Scheduler details
- [Filesystem](Filesystem) - Disk I/O architecture
- [Debugging](Debugging) - Memory safety and crash testing
