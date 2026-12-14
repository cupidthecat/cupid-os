# Source layout

Run `python tools/source_layout.py --headers` from the repository root.
It reads tracked paths, counts lines in the checkout and looks up each
file in the [active build audit](ACTIVE-SOURCE-AUDIT.md). Stage new files
and refresh the audit before counting. The report lists every directory,
including the individual prototype folders. It leaves out TempleOS and
third-party packages.

Run `python tools/source_layout.py --moves` to check for misplaced files
and case-insensitive name collisions. The path list pairs each checked
tool path with its editable checkout path. [Source path list](../../bootstrap/host/source-paths.txt)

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
| `tools`, `docs/bootstrap/prototypes` | Host checks and experiments. |

The Browser has folders for navigation, document parsing, styles, fonts,
graphics, and JavaScript. Ed and Notepad share the text loader under
`src/apps/editor/shared`. The SSH client keeps its channel implementation
in `src/apps/commands/network/ssh`.

The [source path list](../../bootstrap/host/source-paths.txt) records all
143 app moves. Its first column is the checked build path and its second
column is the checkout path. Host builds stage the first name and the
guest maps it back to the editable source. The
[installed inventory](INSTALLED-BIN-INVENTORY.md) records runtime paths.

## Bundled files

| Edit in the checkout | Name in `build/seed` | Used by |
| --- | --- | --- |
| `src/assets/home/` | Image filenames at the root | The installer puts all four images in `/home`. It uses the same `image.bmp` bytes for `/docs/image.bmp`. |
| `src/assets/fonts/` | `system/fonts/` | CupidObj derives the kernel's `_binary_system_fonts_*` symbols from these paths. |
| `tests/fixtures/iso9660/` | `test_iso/` | CupidBuild assembles `big.bin`, reads `fixtures.manifest` and stages `hello.iso` at the root of the FAT volume. |

The guest source inventory lists the assembly, manifest, script and text
fixtures. The host [extra files](../../bootstrap/host/extra-files.txt)
list supplies the binaries and license. Each file appears in one list.
Work disk preparation uses the map to install both asset directories and
the full fixture tree, including files the kernel build does not read.
See [ISO checks](../../wiki/ISO9660.md#testing) for the byte comparison.

## Kernel tests

The ELF and process fixtures moved from `tests/kernel_exec_contract.cc`
and `tests/kernel_process_contract.cc` to `tests/fixtures/kernel/`.
The CPU stand-in moved from `tests/kernel_contract_support/percpu.h` to
`tests/fixtures/kernel/percpu.h`. Only the process build adds its directory
to the include path. Run `python -m unittest tests.test_kernel_exec_process`
to compile both with the kernel sources.

## USB tests

The five host fixtures moved from `tests/` to `tests/fixtures/usb/`.
They keep their filenames. Run them with
`python -m unittest discover -s tests -t . -p "test_usb*.py"` in the
checkout or in the staged tree.

| File | What it checks |
| --- | --- |
| `usb_ehci_quiescence_contract.cc` | Schedule stops and controller halts |
| `usb_uhci_quiescence_contract.cc` | Descriptor lifetime and transfer completion |
| `usb_interrupt_ownership_contract.cc` | Claim, cancel and reuse of interrupt slots |
| `usb_msc_lifetime_contract.cc` | Open block device references after disconnect |
| `usb_reconciliation_runtime.cc` | Port retries and USB address reuse |

## Kernel subfolders

These folders under `src/kernel` contain 191 mapped sources and headers.
The host and installed guest use the same compiler paths.

| Subsystem | New subfolders |
| --- | --- |
| `audio` | `midi`, `opl` |
| `core` | `diagnostics`, `process` |
| `cpu` | `floating_point` |
| `crypto` | `aead`, `certificates`, `digests`, `primitives`, `public_key` |
| `gfx` | `assets`, `drawing`, `fonts`, `images` |
| `gui` | `desktop`, `editor`, `terminal`, `widgets` |
| `lang` | `assembly`, `cupidc`, `cupidc/bindings`, `cupidscript`, `shell` |
| `network` | `ipv4`, `link`, `services`, `transport` |
| `smp` | `interrupts`, `tables` |
| `tls` | `handshake`, `trust` |

## How the checked tools find sources

Edit the files in the table above. The current seeds name their inputs
in the old layout. `make seed-tree` uses CupidC and CupidBuild to stage
the inputs under `build/seed`. Make does this automatically. The build
audit and the checked recipes use the seed names. The editable guest disk
uses the checkout names and translates requests as it opens each file.

After adding a source, stage it in Git and run
`python bootstrap/guest/check_guest_source_plan.py --write-checkout-inventory`.
For a renamed seed input, update the path list in logical name order.
Run `python tools/source_layout.py --write-compiler-paths` to refresh
CupidBuild's approved checkout names. Review the generated table in
`toolchain/cupidbuild/cupidbuild_compile_inputs.inc` alongside the map.
The table keeps compiler input selection independent of a project's files.
Run `python bootstrap/guest/check_guest_source_plan.py --check-project-layout`
from the checkout. It compares the staged Make recipes with
`bootstrap/guest/kernel.layout`. Use `--write-project-layout` to refresh
that file after a change, then review the diff.

## Moves and splits

| Previous path | Current path | Owner and responsibility |
| --- | --- | --- |
| `src/kernel/lang/cupidc/cupidc.cc` | `src/kernel/lang/cupidc/bindings/cupidc_bindings.cc` | Register kernel services and build typed call signatures. |
| `src/kernel/lang/cupidc/cupidc.cc` | `src/kernel/lang/cupidc/bindings/cupidc_desktop.cc` | Register desktop calls, adapt window events and pass files to Notepad. |
| `src/kernel/lang/shell/shell.cc` | `src/kernel/lang/shell/shell_dispatch.cc` | Resolve paths, complete names, route output and run commands. |
| `src/kernel/lang/shell/shell.cc` | `src/kernel/lang/shell/shell_builtins.cc` | Register built-ins, run their handlers and collect multiline input. |
| `src/kernel/lang/shell/shell.cc` | `src/kernel/gui/terminal/ansi.cc` | Decode UTF-8 and line drawing characters alongside ANSI escape sequences. |
| `src/kernel/lang/shell/shell.cc` | `src/kernel/gui/terminal/terminal_app.cc` | Store and scroll the text and color buffers, edit rows and save or restore the main screen. |
| `src/kernel/gfx/drawing/gfx2d_assets.cc` and `.h` | `src/kernel/gfx/assets/` | Load images, bitmap fonts and sprites. The sprite pool and drawing routines moved here from `gfx2d.cc`. |
| `src/kernel/gfx/drawing/gfx2d_icons.cc` and `.h` | `src/kernel/gfx/assets/` | Register desktop icons, draw them and save their positions. |
| `src/kernel/gfx/drawing/gfx2d.cc` | `src/kernel/gfx/drawing/gfx2d_effects.cc` | Color picker, filters, shadows, plasma, animation timing and particles. |
| `kernel/cpu/isr.asm` | `src/kernel/cpu/isr.asm` | CPU interrupt and exception entry. The object moved from `kernel/cpu/isr.o` to `src/kernel/cpu/isr.o`. |
| `kernel/core/context_switch.asm` | `src/kernel/scheduler/context_switch.asm` | Scheduler stack handoff. The object moved from `kernel/core/context_switch.o` to `src/kernel/scheduler/context_switch.o`. |
| `kernel/cpu/simd_intrin.h` | `src/kernel/cpu/simd_intrin.h` | Packed vector declarations. The CupidC frontend reads this header directly. |
| `boot/boot.asm` | `src/boot/boot.asm` | BIOS loader. Its output stays in `boot/boot.bin`. |
| `kernel/smp/smp_trampoline.S` | `src/kernel/smp/smp_trampoline.S` | AP startup. The wrapper moved from `kernel/smp/smp_trampoline.o` to `src/kernel/smp/smp_trampoline.o`. |
| `kernel/doom/raster_i386.asm` | `src/kernel/doom/raster_i386.asm` | Doom drawing and fixed-point math. The object moved from `kernel/doom/raster_i386.o` to `src/kernel/doom/raster_i386.o`. Its C header stays in the Doom include path. |
| `kernel/core/scheduler.cc`, `scheduler.h` | `src/kernel/scheduler/legacy/` | The archived queues stay together. The active scheduler lives in `src/kernel/core/process/process.cc`. |
| `kernel/gui/notepad.cc`, `terminal_ansi.cc` | `src/kernel/gui/legacy/` | The desktop uses `src/apps/bin/notepad.cc` and the terminal uses `src/kernel/gui/terminal/ansi.cc`. The two old headers still have active callers under `src/kernel/`. |
| `kernel/lang/cupidc_runtime.cc`, `cupidc_runtime.h` | `src/kernel/lang/runtime/` | Unlinked array and hash table draft. |
| `bin/*.cc`, `bin/*.h` | `src/apps/bin/` | 107 programs, the shared `ctxt.cc` include and seven runtime headers. |
| `bin/browser/*.cc`, `bin/browser/*.h` | `src/apps/bin/browser/` | 26 browser fragments and three generated CSS headers. |
| `bin/build.cup` | `src/apps/legacy/build.cup` | Historical script for compiling a short list of programs. |
| `bin/legacy/*.cc` | `src/apps/legacy/*.cc` | Seven archived sources retain their filenames. |
| `bin/old_cc2.cc`, `bin/old_cc2_single.cc` | `src/apps/legacy/old_cc2.cc`, `src/apps/legacy/old_cc2_single.cc` | The archived compiler and its fixture no longer need special exclusions from the app list. |
| `toolchain/native_utf8.cc`, `native_utf8_entry.cc` | `toolchain/hosted/native-windows/` | Native Windows file and process calls, environment access and command-line conversion. All six tools share `toolchain/shared/native_utf8.h`, which the SDK lists at its original path. |
| `tools/gui_terminal_smoke.py` | `tools/gui_terminal_capture.py` | Read QEMU screenshots, count changed pixels and check WAV recordings. The guest release test shares the PPM reader. |
| `tools/build_graph_audit.py` | `tools/build_graph_pe32.py` | Check Windows runtime calls and the PE32 linker interface, publication order, section layout and imports. |
| `tools/build_graph_audit.py` | `tools/build_graph_ast.py` | Find live Python statements and compare syntax trees across Python versions. |
| `tools/build_graph_audit.py` | `tools/build_graph_windows.py` | Check Windows stage commands, executable comparisons, native runs and the independent PE32 reader. |
| `tools/build_graph_audit.py` | `tools/build_graph_make.py` | Read GNU Make rules and follow content and scheduling dependencies. |
| `tools/build_graph_audit.py` | `tools/build_graph_profile.py` | Check the CupidObj profile manifest, its header inputs and writer order. |
| `tools/build_graph_audit.py` | `tools/build_graph_publication.py` | Check SDK sources, compiler and linker tables, stage comparisons and publication. |
| `tools/build_graph_audit.py` | `tools/build_graph_seed_runner.py` | The build audit delegates checks of seed runner commands and arguments to this Python module. |
| `bootstrap/host/driver.cc` | `toolchain/cupidbuild/observed_file.cc` | Read observed files, hash their contents and format digests. |
| `bootstrap/host/driver.cc` | `toolchain/cupidbuild/object_receipt.cc` | Pair kernel objects with their inputs, check bytes before reuse and publish the new receipt. |

The assembly files already built separately. The Python extraction changes
how the audit runs. The two CupidBuild modules each have a private header and build
as separate objects on Windows and Linux.

### App paths

For example, Make reads `src/apps/bin/ls.cc`. CupidObj uses `bin/ls.cc`
for the object symbols and the installation table. The guest kernel build
reads the same file under `/home/project` and drops `src/apps/` when naming
the symbols. The shell still opens `/bin/ls.cc`.

### Guest workers

These files moved from `bootstrap/guest/` and kept their filenames.
The guest project still builds 29 objects in the order listed in
[`sources.job`](../../bootstrap/guest/selfhost/sources.job).

| Destination | Files |
| --- | --- |
| `toolchain/cupidasm/guest` | `cupidasm_guest.cc`, `guest_raw_assembly.cc` |
| `toolchain/cupidbuild/guest` | `cupidbuild_guest.cc`, `cupidbuild_kernel.cc`, `cupidbuild_project.cc`, `cupiddisk_guest.cc` |
| `toolchain/cupidc/guest` | `cupidc_engine.cc`, `cupidc_engine.h`, `cupidc_bundle.cc`, `cupidc_bundle.h`, `cupidc_guest.cc` |
| `toolchain/cupiddis/guest` | `cupiddis_guest.cc`, `cupidksyms_guest.cc` |
| `toolchain/cupidld/guest` | `cupidld_guest.cc` |
| `toolchain/cupidobj/guest` | `cupidobj_guest.cc`, `cupidinstall_guest.cc` |
| `toolchain/shared/guest` | `guest_job.cc`, `guest_job.h`, `guest_build.h` |

### Toolchain fixtures

These files moved from `toolchain/tests/` to subdirectories of that
folder. The filenames stayed the same. For example, the heap cases
now live in `toolchain/tests/hosted/runtime/`. The checked SDK still
reads its contracts and their dependencies from `bootstrap/host/inputs.inc`.

CupidDis builds three objects. The driver, `cupiddis_contract.cc`,
owns the command line, output checks and relocatable object tests.
In `toolchain/tests/cupiddis/`, `raw_contract.cc` tests raw instruction
streams and maps. `images_contract.cc` tests anchors, ELF executables
and PE images. All three include `contract.h` and link into the same
`cupiddis-contract.elf`.

<details>
<summary>Paths for the 56 standalone fixtures</summary>

| Subdirectory | Files |
| --- | --- |
| `bootstrap` | `artifact_size_policy_contract.cc`, `seed_manifest_iso_profile_contract.cc` |
| `cupidbuild/artifacts` | `cupidbuild_artifact_allocation_contract.cc`, `cupidbuild_artifact_race_contract.cc`, `cupidbuild_candidate_extent_contract.cc`, `cupidbuild_jpeg_contract.cc`, `cupidbuild_previous_output_contract.cc`, `cupidbuild_user_elf_contract.cc` |
| `cupidbuild/disk` | `cupidbuild_disk_input_discovery_contract.cc` |
| `cupidbuild/host` | `cupidbuild_frozen_stream_contract.cc`, `cupidbuild_hash_workload.cc`, `cupidbuild_host_runner_contract.cc`, `cupidbuild_observer_batch_contract.cc`, `cupidbuild_observer_directory_snapshot_contract.cc`, `cupidbuild_observer_kind_contract.cc`, `cupidbuild_snapshot_blocks_contract.cc`, `cupidbuild_stream_contract.cc` |
| `cupidbuild/iso` | `cupidbuild_iso_capture_contract.cc`, `cupidbuild_iso_image_contract.cc`, `cupidbuild_iso_inventory_contract.cc`, `cupidbuild_iso_publication_contract.cc` |
| `cupidc/runtime` | `cupidc_flexible_array_runtime.cc`, `cupidc_frame_load_runtime.cc`, `cupidc_mixed_wide_mutation_runtime.cc`, `cupidc_rotate_call_runtime.cc`, `cupidc_rotate_leaf_runtime.cc`, `cupidc_stack_transfer_entry_contract.cc`, `cupidc_stack_transfer_runtime.cc`, `cupidc_wide_pointer_runtime.cc` |
| `cupiddis` | `cupiddis_kernel_adapter_contract.cc` |
| `cupidobj` | `cupidobj_disk_stream_contract.cc` |
| `hosted/runtime` | `hosted_fgets_contract.cc`, `hosted_heap_density_contract.cc`, `hosted_heap_fault_contract.cc`, `hosted_heap_thread_contract.cc`, `hosted_putchar_contract.cc`, `hosted_strtoull_contract.cc`, `hosted_update_modes_contract.cc`, `hosted_wide_file_contract.cc` |
| `hosted/windows` | `hosted_windows_thread_contract.cc`, `hosted_windows_thread_exit.asm`, `windows_long_path_contract.cc`, `windows_utf8_contract.cc`, `windows_utf8_entry_contract.cc` |
| `shared/abi` | `user_abi_allocation_probe.cc`, `user_abi_observer_probe.cc` |
| `shared/elf32` | `elf32_oracle.cc` |
| `shared/paths` | `native_utf8_argv_contract.cc`, `native_utf8_fault_contract.cc`, `path_encoding_contract.cc` |
| `shared/storage` | `disk_image_contract.cc`, `disk_stage_contract.cc`, `fat16_allocation_contract.cc`, `fat16_names_contract.cc`, `fat16_stage_contract.cc`, `iso_fixture_bundle_contract.cc` |

</details>

## Review queue on December 13, 2026

The remaining production file with at least 2,000 lines is
`toolchain/cupidld/cupidld.cc`. The audit also reports three test fixtures.

### CupidC preprocessor

The hosted SDK and guest tools compile the five preprocessor sources as
separate objects. `cupidc_pp.h` remains the public interface. The new
files share a private header under `toolchain/cupidc/preprocessor`.

| Code moved from `toolchain/cupidc/cupidc_pp.cc` | Current owner |
| --- | --- |
| Request validation, macro definitions, diagnostics, and output | `toolchain/cupidc/cupidc_pp.cc` |
| Newline normalization, line splices, and token scanning | `toolchain/cupidc/preprocessor/cupidc_pp_lex.cc` |
| Argument substitution, rescanning, stringification, and token pasting | `toolchain/cupidc/preprocessor/cupidc_pp_expand.cc` |
| Conditional-expression parsing and arithmetic | `toolchain/cupidc/preprocessor/cupidc_pp_condition.cc` |
| Include files, packing, presumed locations, and conditional groups | `toolchain/cupidc/preprocessor/cupidc_pp_directives.cc` |

### CupidC IR

`cupidc_ir.cc` validates and lowers a translation unit. The compiler
links the following modules from `toolchain/cupidc/ir`.

| Module | Responsibility |
| --- | --- |
| `cupidc_ir_assembly.cc` | Validate i386 assembly constraints and record inline assembly. |
| `cupidc_ir_types.cc` | Match types, qualifiers, and conversions. |
| `cupidc_ir_stack.cc` | Track temporary values, instruction references, and branch patches. |
| `cupidc_ir_expressions.cc` | Lower expression, call, and builtin nodes. |
| `cupidc_ir_arithmetic.cc` | Lower scalar operations and short-circuit expressions. |
| `cupidc_ir_stores.cc` | Lower assignments, updates, and bit-field mutations. |
| `cupidc_ir_initializers.cc` | Lower object declarations and initializers. |
| `cupidc_ir_control.cc` | Lower loops, switches, labels, and jumps. |
| `cupidc_ir_functions.cc` | Prepare function scope and check the finished body. |

### CupidC frontend and emitter

`cupidc_frontend.cc` owns the parser entry point. The sources under
`toolchain/cupidc/frontend` build the type graph, declarations, expressions,
statements and initializers. Separate files parse and check inline assembly.
The publication module validates and copies the completed translation unit.

`cupidc_emit.cc` owns object emission. The sources under `toolchain/cupidc/emitter`
build sections and static data, encode i386 instructions, and lay out function
frames and calls. The floating-point, wide-integer, and assembly paths have
their own files.

Both groups use private headers for shared state and compile each source
as its own object. Their public headers and logical entry point paths stay
in place.

### CupidASM, CupidDis and x86

| Code moved from | Current owners |
| --- | --- |
| `toolchain/cupidasm/cupidasm.cc` | The entry point starts the assembly job. Separate files in `toolchain/cupidasm` scan source text, parse statements, evaluate expressions, lay out sections, and write raw or ELF32 output. |
| `toolchain/cupiddis/cupiddis.cc` | The entry point opens the input and dispatches the report. Separate files in `toolchain/cupiddis` handle raw ranges, validation, report ordering, code rendering and metadata. |
| `toolchain/shared/x86.cc` | The instruction catalogue stays in `toolchain/shared/x86.cc`. `toolchain/shared/x86/x86_encode.cc` writes instructions and `x86_decode.cc` reads them. |

The hosted and guest builds link each file as an object. The kernel links
the CupidASM, CupidDis and x86 objects alongside their existing adapters.

### Other source splits

In the browser, `js_values.cc` converts and compares values.
`js_interp.cc` manages the value stack, scopes and evaluation.
`js_selftest.cc` runs the checks behind `browser --selftest`.

Notepad keeps the event loop and dialogs in `notepad.cc`. The editor
includes `notepad_document.h` for edits and undo, `notepad_view.h` for
drawing and scrolling, and `notepad_ctxt.h` for links and the console.
CupidC compiles each application with its includes in one unit.

The desktop handles input and caches the workspace. In `gui/widgets`,
`gui_widgets.cc` draws the background dialog and `gui_themes.cc` saves
settings in `/home/.desktop_bg.conf`. The BMP reader in `gfx/images/bmp.cc`
scales rows directly into the new wallpaper buffer. If loading fails,
the desktop keeps the previous image.

In `toolchain/cupidc`, the hosted parser recognizes floating tokens,
selects their type from the suffix and reports errors at the source
location. It calls `ctool_c_floating_bits` through `cupidc_type.h`.
The separately compiled `cupidc_type.cc` owns target layouts and
rounding for decimal and hexadecimal literals. That brought
`cupidc_frontend.cc` from 24,716 to 23,811 lines and `cupidc_type.cc`
from 1,015 to 1,748. Both keep their existing build paths.

The shell compiler driver in `lang/cupidc/cupidc.cc` reads source files,
runs the REPL and manages compiler buffers. Moving the kernel calls into
`bindings/` cut the driver from 3,676 lines to 824. The two binding
modules share `cupidc_bindings.h` and register all 557 functions in
their original order. A registration failure now frees both buffers
and stops initialization. Previously the driver reported success.

The checked seed built the three objects in 227,696 bytes, down from
267,508. The modules call `cc_bind_typed` to fill in each signature.
The old macro emitted that setup code at every typed registration.

The kernel check rebuilt 160 tracked sources twice and compared all
161 production objects with direct CupidC output. The guest compiler
produced the same three objects as the host. In QEMU, the JIT, the
saved ELF and the REPL all returned 65,578 for `FP_ONE() + ntohs(htons(42))`.
This calls both binding modules. The failure test checks buffer cleanup
in both compilation modes.

Windows rejected the build record when a manual changed during the
build. With the manuals in place, the two hosts agreed on all
445 CupidDis inputs, a 9,263,680-byte kernel and a 200 MiB image.
Stages three and four matched for all six tools on each host.

The native fixture once inserted two mock methods at a macro cleanup
line. Moving the macros broke both calls. The fixture now passes those
methods to its registration builder. The kernel object test also keeps
its temporary source outside the tree so a concurrent audit can run.

`cupidc_lex.cc` handles directives, token scanning, lexer checkpoints
and numeric literal conversion. Both the driver and scanner use `cupidc.h`.
Use `cc_lex_advance` to read a token into `cc->cur`. Use `cc_lex_next` for a
copy that survives the next read.

Start in `cupidc_parse.cc` for a file or a REPL line. It now has 1,154
lines, down from 12,543. The kernel compiles the other 14 modules in
[`parser/`](../../src/kernel/lang/cupidc/parser) separately.

| To change | Start in |
| --- | --- |
| Diagnostics or token handling | `cupidc_tokens.cc` |
| Types, sizes or constants | `cupidc_types.cc`, `cupidc_constants.cc` |
| Declarations and function bodies | `cupidc_declarations.cc`, `cupidc_functions.cc` |
| Calls and function pointers | `cupidc_calls.cc`, `cupidc_callbacks.cc` |
| Operators, subscripts or stores | `cupidc_expressions.cc`, `cupidc_primary.cc`, `cupidc_assignment.cc` |
| Loops, branches or returns | `cupidc_statements.cc` |
| Instruction encoding or inline assembly | `cupidc_machine.cc`, `cupidc_inline_asm.cc` |
| Name lookup or rollback | `cupidc_symbols.cc` |

The old parser kept the last expression, the last declarator and both
rollback logs in globals. A second compiler could overwrite those values or
hit a nested transaction error. Each `cc_state_t` now owns them. Two bitmaps
track which symbols already have a saved value, replacing a scan on every
write. Each session uses about 97 KiB more heap. The kernel no longer
reserves the shared logs.

Floating point and packed results already used XMM0. Removing the unused
register allocator left the generated code unchanged. The original and
split parsers produced identical bytes in 281 JIT, 183 ELF and 22 REPL
runs. Another 682 diagnostic results matched after accounting for the
output filename. The session test interleaves two transactions, rolls one
back, commits the other and checks that a nested transaction still fails
within a session.

The checked seed compiled 174 tracked kernel sources. All 175 production
objects matched the compiler when built through CupidBuild. The Windows
and Linux builds agreed on 459 CupidDis inputs, both ELF links, the
bootloader, the 9,272,888-byte kernel and the 200 MiB disk. Each host
reproduced its six tools in stages three and four. In two QEMU boots,
Cupid OS rebuilt all 15 parser objects byte for byte. The shell tests
covered redirection and called both binding modules from the JIT, an
ELF file and the REPL.

Anonymous structs now get a fresh table slot without reserving a name
in the program. The old counter could cause a redefinition error when
a file declared `struct __anon_struct_0`. Both declaration orders now
work in the JIT and in saved programs. A separate test checks that the
anonymous declaration leaves an undeclared tag incomplete. The type
parser object fell from 33,768 to 32,732 bytes. The guest reproduced
the smaller object from source. In QEMU the JIT and the saved ELF both
printed `844` for an eight-byte typedef and two four-byte tags.

`cupidc_elf.cc` handles arithmetic, data layout, forward references and
jump fixups. JIT and AOT use the same instructions. Only AOT writes an ELF
file.

The kernel builds three objects for the assembler commands. In
`lang/assembly`, `as.cc` loads the program, registers kernel bindings and
runs JIT code. The JIT region checks and recovery filenames moved from
`as.cc` to `as_elf.cc`, alongside linking and output recovery. The VFS
callbacks moved to `lang/ctool_kernel.cc`. The shell still uses `as.h`.
The source paths stayed the same. The host tests compile `as_elf.cc` and
`dis.cc` directly from the checkout or from the staged SDK tree.

In `lang/shell`, `shell.cc` owns terminal state, input history and nested
JIT sessions. It uses `ansi_process_cell` to decode escape sequences and
`terminal_app.h` to update the grid. The three objects share the private
interface in `shell_internal.h`. Callers still use `shell.h`.

The 80-byte editor used to drop the end of a command. A redirected
CupidC declaration lost its closing brace and left the shell waiting
for another line. The GUI and text shell now accept 255 bytes per line.
Both cancel longer input before it reaches history or the REPL. QEMU
kept the redirect at 255 bytes and left the file alone at 256. Native
tests cover history recall and Tab completion at the limit.

The compiler checks read the shell enum from `shell_builtins.cc` and
initializer code from `cupidc_declarations.cc`. The old XMM helpers are
gone. The `unused` check reads the declaration in `feature24_widetypes.cc`.
The C11 front end rejects its file-scope `register` and keeps the attribute
when the storage class is omitted. The enum, attribute, IR and object
checks passed with the new paths.

The release seeds predate the shell and compiler input lists. Make builds
CupidBuild from the checkout with the checked tools, then uses it for
21 `compile-kernel` jobs. The compiler still comes from the seed.
The host and installed guest both link `shell.o`, `shell_builtins.o` and
`shell_dispatch.o` in that order.

The host startup list used to share the name `ASM` with the kernel
assembler. The nested build picked up the wrong value. The host now
uses `HOST_STARTUP`. On Windows, let the bootstrap finish before
rebuilding its running driver. The Windows bootstrap uses two workers.

The kernel check rebuilt 158 tracked inputs twice and compared all
159 production objects, including generated symbols, with direct
CupidC output. QEMU built the three shell objects from the installed
sources. They matched the host copies. A separate boot exercised
assembly, disassembly, JIT output redirection and a missing filename.
The original size check rejected the new kernel. After rebuilding the
six changed manuals, both hosts agreed on all 443 CupidDis inputs, the
9,303,420-byte kernel and the 200 MiB disk. The size policy records
the measured lengths. Stages three and four matched for all six tools
on both hosts.

The two drawing APIs share one target and clip rectangle in
`gfx/drawing/graphics.cc` (1,667 lines). That module draws shapes,
text and gradients and copies pixels between surfaces.
`gfx/drawing/gfx2d.cc` now has 1,726 lines. It manages the surface pool,
fullscreen ownership, frame timing, window controls and modal input.
The build links both objects. Programs still call the same functions.

In `gfx/assets/gfx2d_assets.cc`, the file picker reads directories, sorts
entries and checks the final path. Its controls and hit boxes share
a layout in `gui/ui.cc`.

The FAT16 driver now has 1,825 lines. Root and subdirectory listings
share one sector reader and one formatter for 8.3 names. The driver
keeps its allocation and directory state together.

## File headers

Use one Doxygen block for both `.cc` and `.h`. Put the filename in
`@file`, write one sentence for `@brief` and follow it with a blank
comment line and a short paragraph. Keep license notices above it.
Assembly headers describe the filename, purpose, CPU mode and any
register, stack or handoff requirements. Use semicolons for CupidASM
and NASM. The Windows test helper `windows_i386_stack.S` uses Clang
with AT&T syntax, so its comments start with `#`. See
[`ata.h`](../../src/drivers/ata/ata.h) and [`boot.asm`](../../src/boot/boot.asm).

The header scan passes for all 878 project files. The review used #44
as its baseline. The scan checks structure. Read the code to check what
a header says.
The inventory skips 186 imported files and four generated files.
Local Doom header stubs remain in scope.

The [suffix migration](../adr/0513-use-cc-for-retained-c-sources.md) left no
tracked Cupid OS `.c` files. Host comparison fixtures still use C mode.
Earlier work below includes private includes. Count those as organization
within an existing compilation unit.

## Production compiler and linker tests

The 2,458-line production test module now has separate compiler and user
linker suites. Their binary fixtures live in `tests/cupidc_production_fixtures.py`.
Run both suites and the input-freeze checks together with:

```sh
python -m unittest tests.test_cupidc_production tests.test_user_link_production tests.test_cupidc_production_compile_freeze
```

The split keeps the test cases and assertions intact. All 64 tests passed
on Windows.

## Preprocessor tests

The 5,775-line preprocessor suite now has a 933-line runner and four
private includes for source handling, directives, macros and header lookup.
Its 40 test modes and compiled artifacts match the earlier suite.

## Toolchain manifest tests

The 2,022-line Python suite moves release and inventory checks into a
760-line module. The original entry point keeps all 75 test names.

## Assembler, object and layout tests

Four suites move assembly source cases, artifact publication, disk and
ISO fixtures, and type layout stress cases into private includes. Each
runner and include fits under 2,000 lines. All 40 modes remain available
through the same commands.

## Kernel compiler tests

The 2,555-line kernel compiler suite has separate files for Make recipes
and compiler operations. The test modules and the Doom suite share one
fixture file for ELF objects and expected inputs. Each test body kept
its original assertions. The three files have 739, 963 and 901 lines.
All 36 tests in the two new suites passed on Windows.

The 2,348-line kernel frontier suite now keeps its source lists and fake
compiler in a 376-line fixture module. The 1,953-line suite keeps its Make
entry point. The split drops an unused seed helper. All 39 focused tests
passed on Windows and WSL.

## Doom production tests

The 2,456-line Doom suite now separates compiler and Make coverage from
input-manifest publication. The modules have 1,109 and 1,327 lines. They
share a 49-line fixture that creates the source and seed tree. The split
preserves all 44 test cases and their assertions. The suites passed on
Windows with two platform skips and WSL with one.

## CupidASM command-line tests

The 2,409-line assembler suite now keeps raw image and range-map recovery
tests in an 831-line module. The 1,596-line command-line module keeps the
existing test names and builds CupidASM once. The 49-case suite passed on
Windows and WSL with four platform skips on each host.

## CupidDis and CupidObj command-line tests

The disassembler keeps raw decoding and range-map checks in a 655-line
module. Its 1,899-line command-line suite still runs all 37 cases under the
same names. It passed on both hosts with one Windows skip.

CupidObj keeps typed profile checks in a 769-line module. The 1,925-line
command-line suite still provides the build helper used by the ISO tests.
The two suites passed 58 cases on WSL and on Windows with three skips.

## Toolchain manifest tests

The 2,761-line manifest suite now has a 1,943-line test module and an
867-line fixture module. The runner tests use the same request fixtures.
All 102 cases passed on WSL. Windows passed with three platform skips.
The first pair shared a checkout and hit the root-change guard. Both
retries ran in separate checkouts and kept that guard enabled.

## CupidBuild command-line tests

The 6,502-line suite now keeps assembly, image publication, Doom profile
publication, checked execution and seed contracts in their own modules.
The main suite still builds the CLI once and collects the same 148 tests.
Each file stays under 1,600 lines. The suite and both fixture consumers
ran 166 cases on Windows and WSL, with 12 and eight platform skips.

## Hostbuild tests

The 5,088-line suite now keeps disk, ISO, symbol and JPEG cases in four
modules. Each stays under 1,800 lines. The original entry point still runs
all 90 tests under the same names. Windows and WSL passed with one skip each.

## Native contract runner tests

The 3,944-line suite now separates publication and user ABI cases from
contract planning. The four files each stay below 1,700 lines and share
ELF and process fixtures. All 84 cases kept their unittest names and
assertions, and passed on Windows and WSL.

## QEMU terminal smoke test

`tools/gui_terminal_smoke.py` drives QEMU and checks the resulting output.
`tools/gui_terminal_contracts.py` holds the command sequence and the expected
serial output. The split left a 1,912-line runner, and its command-line entry
point stays the same. All 160 terminal, fullscreen and user-runtime tests
passed on Windows.

The 4,486-line terminal test suite now has separate modules for terminal
input and capture, the frontier runtime, and program-specific evidence.
The modules share their serial, disk and monitor fixtures. All 160 tests
passed again across the new module paths.

## Doom libc shim

`src/kernel/doom/dglibc.cc` contains the runtime adapters. Its private storage,
formatting and lifecycle tests live in `src/kernel/doom/dglibc_selftest.inc`.
CupidC still compiles them in one translation unit so the tests can use
private helpers without exporting them. Make now tracks the included file
along with the rest of the Doom compiler profile.

The split leaves the two files at 1,281 and 909 lines. The first preview
moved an assertion's source line and changed one byte in the object. Keeping
the file header's line count restored the exact 88,972-byte object on WSL
and Windows. The two Doom suites passed 46 tests on WSL with one skip.
The four-vCPU guest passed the installed `dglibc_test`, including its
HomeFS batch check.

The include also enters the kernel frontier's 488-file input snapshot.
The fresh WSL build supplied all 156 production objects for the frontier
fixture. Its FAT16, x86 and EHCI object bytes exposed stale locks from earlier
changes. Every frontier assertion passed against the measured objects and
snapshot from this build.

The standalone replay compiled all 156 sources twice and reached the
output assertions with matching stage pairs. That run still held the old
EHCI expectation. Independent readback matched 311 saved objects against
the checked kernel build. The replay's temporary directory closed before
readback retained the second x86 object.

## Doom configuration

The 2,540-line configuration source now keeps the default and extended
variable tables in `src/kernel/doom/src/m_config_defaults.h`. The original file
keeps loading, saving and binding. The two files have 1,097 and 1,475 lines.
The first split used an `.inc` file, which Make tracked but the source
line count omitted. The private header keeps the tables in that count.
The profile manifest includes the new file on both hosts. The checked builds
each reproduced the preceding 42,408-byte object exactly. The 44 Doom build
and manifest cases passed on Windows and WSL with their platform skips.
The guest compiler rebuilt the split source and matched the same object.

## Doom map object tables

`src/kernel/doom/src/info.cc` now keeps actors, pickups and scenery in three
private headers. The table stays in enum order and uses one translation
unit. The four files each stay below 1,600 lines. The fixed production
recipe on Windows and WSL reproduced all 51,200 bytes of `info.o`.
CupidC compiled the split source inside Cupid OS and matched the same bytes.

## Bootstrap test file headers

Sixteen test files now describe their purpose in Doxygen file headers.
Their Python syntax trees match the originals. The Windows run passed all
157 cases with three platform skips.

## Checked seed and fixed-point tests

The 12,165-line seed suite moved its cases and shared fixtures into files
under 1,900 lines. The original unittest module still exposes all 156 tests.
The current source fixtures include the shared JPEG validator. Historical
stage fixtures keep their original inventories. The Doom checks pin all
parts of the split libc shim and still expect the same emitted object.
The focused WSL run covered 191 tests with 17 platform skips. The Windows
cases passed across the focused run and a separate native stage preparation.

## Kernel compiler wrapper

`tools/cupidc_kernel_compile.py` keeps the command and publication path.
`tools/cupidc_kernel_inputs.py` records each source's dependency list, and
`tools/cupidc_i386_object.py` validates the emitted ELF objects. The three
files stay under 1,900 lines. Make and the audit track both dependencies.

## CupidC object tests

`toolchain/tests/cupidc_object_contract.cc` dispatches 90 modes. Find the
entry points in `toolchain/tests/cupidc_object/modes.h`. Each of the 34
modules in that directory compiles separately. For example, `static_data.cc`
runs one compiler job through failures and retries. It calls `integer.cc`
and `literals.cc` with the same job and buffer. The i386 instruction
model lives in `execution.cc`. The hosted source table lives in `hosted.cc`.

The driver used to hold all 44,637 lines. Its 351 lines now select a test
and pass along the arguments. The modules under `cupidc_object/` own the
following checks.

| Modules | What they check |
| --- | --- |
| `support`, `static_data`, `static_checks` | Jobs, translation unit snapshots, retry behavior and object layout |
| `integer`, `narrow`, `bit_fields`, `control` | Repeated emission, integer widths, field writes, branches and weak symbols |
| `declarations`, `literals`, `aggregates`, `automatic` | Block scope, relocations, initializer stores, local storage and call alignment |
| `pointers`, `wide_values`, `wide_ops`, `wide_calls` | Indirect calls, arithmetic and i386 argument passing |
| `execution`, `scalars`, `conversions`, `extended` | Instruction execution, literal bits, conversions and long double layout |
| `floating_math`, `transport`, `powers`, `transcendentals` | Comparisons, floating calls and x87 math routines |
| `inline_asm`, `ports`, `descriptors`, `simd` | Operand constraints, atomics, I/O, system registers and processor state |
| `entry`, `attributes`, `returns`, `bridges` | Startup, code generation policy, second returns and calling conventions |
| `file_math`, `file_fabs`, `hosted` | File-scope math wrappers, host adapters and self-hosted links |

The 6,059-line Python suite moved emission, assembly, hosted tool and
compiler profile cases into separate files. The original module keeps the
fixed-point test and all 118 unittest names. Every test body stayed the same.
Windows and WSL each passed 117 cases on the first run. The remaining case
passed on both after six stale object fingerprints were refreshed.

## CupidLD format tests

The linker test keeps its ELF and common fixtures in `cupidld_contract.cc`.
The fixed-layout and import tests live in `cupidld_pe32_cases.inc`. Both
files stay under 1,800 lines. On Windows and WSL all eight linker cases
passed, and checked CupidC still emitted the same 125,088-byte object.

## Private CupidC tests

The 98 cases from `tests/private_cupidc/integers_1.py` now live in four
files in the same directory. Run them with the rest of the compiler tests
through `python -m unittest tests.test_private_cupidc_call_abi`.

| File | Coverage |
| --- | --- |
| `integer_storage.py` | Integer updates, halfwords, array layout and parameter conversions |
| `pointer_updates.py` | Const checks, pointer indexing and writes through call results |
| `integer_expressions.py` | Short circuits, constant evaluation and unsigned arithmetic |
| `wide_integers.py` | 64-bit arithmetic, switch labels, literals and i386 calls |

## Build graph tests

The 152 cases cover Make rules, source inventories, compiler profiles
and fixed-point checks. Run `python -m unittest tests.test_build_graph_audit`
in `build/seed` after `make seed-tree`. This suite checks the paths that
the staged Makefile passes to the tools.

## Build graph source scanner

`tools/build_graph_features.py` scans C and assembly, records feature counts,
and keeps examples with their original line numbers. The audit driver records
the scanner's hash with the other build controls. The scanner matches C
punctuators longest first, so `>>=` stays one token.

`tools/build_graph_fixed_point.py` checks the source lists, link order
and bootstrap stages. `tools/build_graph_behavior.py` checks the commands
and results for successive tool generations. Both use a UTF-8 line index
in `tools/build_graph_ast.py` to read the bootstrap script. The audit
driver now has 6,636 lines.

`tools/build_graph_pe32.py` checks the Windows runtime and CupidLD
sources. `tools/build_graph_windows.py` checks the stage commands,
the independent PE32 reader, Windows execution and failed links.

The SDK audit compares each compile and link table in
`toolchain/hosted/sdk_stage_link.cc` with the plans in
`tools/cupidc_toolchain_contracts.py`. The order of link inputs matters.
The SDK compares 53 contract objects and 16 programs across stages.
Both host installers check the object list against the source inventory.
Earlier publications retain their original 17 or 19 object records.

`tools/build_graph_preprocessor.py` checks include operands, line directives,
conditionals, pragmas, and `#exe` blocks. The audit uses the same include
parser for these checks and for the source closure. It records the directive
module's hash with the other build controls. The module also owns the
profile and manifest types. It renders both the translation unit counts
and the X-macro cases that the CupidC preprocessor contract compiles.

`tools/build_graph_report.py` renders the collected audit as JSON and
Markdown. Its 425 lines cover report formatting. Both formats reproduce
the prior audit byte for byte when given the same data.

`tools/build_graph_kernel_inputs.py` lists the 188 expected kernel source
closures. The audit checks the build against this list, independently of
the compiler wrapper's capture table. A source-built CupidBuild publishes
the shell and compiler modules added since the last seed release.

## Host build commands

`hostbuild.py` keeps the command line, checked assembly and code validation.
Separate modules own disk images, ISO fixtures, retained code paths and
asset generation. All five files stay under 1,800 lines. The 181 build,
validation and artifact cases passed on Windows and WSL with platform skips.

## Browser styles

`style.cc` sets defaults and parses CSS values. `style_properties.cc`
applies declarations to the computed style. `style_cascade.cc` matches
selectors and resolves priority and inheritance. The Browser includes
all three in order, and each file has fewer than 1,300 lines.

## x86 format tests

The assembly inventory checks 2,251 statements in 41 active files.
Two files contain only directives. The old scanner grouped `[esi+edx]`
with `[esi+24]`. It now distinguishes a register index from a constant
displacement and keeps 16-bit register pairs separate. This brings
the checked set to 214 cases across both CPU modes. The inline assembly
audit counts 237 sites in 43 files.

CupidASM and NASM agreed on the bytes for all 30 new or updated cases.
The stage-three and stage-four tools built identical x86 contract
objects and executables. The 25 host checks passed on Windows and
Linux, and all 16 contract commands passed with the rebuilt Linux tools.

The preprocessor checks 214 assembly calls and 129 inline calls. Its
old count of 194 rejected the expanded list. A copy with one missing
row must report exactly 213 assembly calls and 129 inline calls.

The x86 runner shares its fixtures across two private includes. One
covers integer forms, padding and condition codes. The other covers
addressing, relocations, system instructions and SIMD. All three files
stay under 2,000 lines. The contract manifest requires both includes
when building from current source.
