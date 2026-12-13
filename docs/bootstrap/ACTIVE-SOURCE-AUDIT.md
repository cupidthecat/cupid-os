# Active build and source audit

This file is generated deterministically by `tools/build_graph_audit.py` from the supported Make graph and source tree.

## Scope

- Root Make target: `all`
- Supplemental builds: `user:all`, `toolchain:all`
- Active source inputs: 903
- Unreachable source-like files: 112
- Reachable output transforms: 467
- Distinct feature requirements: 266
- Make conditionals use the canonical `OS=Windows_NT` graph and the C locale fixes wildcard order on every host. Direct Linux build tests cover the Linux execution branch.
- The `TempleOS/` reference tree is excluded.
- Source and control-file SHA-256 values use canonical LF text bytes.

Generated C translation units are recorded as reachable build inputs but have no source hash or lexical features; their content is owned by the recorded generator transform.

## Active language inputs

| Language | Files |
| --- | ---: |
| `assembly` | 41 |
| `c_header` | 377 |
| `cupid_c` | 485 |

## Source cohorts

| Cohort | Files | Checked-source lines |
| --- | ---: | ---: |
| `boot_assembly` | 1 | 303 |
| `cupid_asm_demo` | 22 | 1559 |
| `cupid_c_browser_fragment` | 26 | 19579 |
| `cupid_c_program` | 108 | 21678 |
| `cupid_c_runtime_header` | 7 | 2304 |
| `cupidasm` | 7 | 10075 |
| `cupidc` | 10 | 20449 |
| `cupiddis` | 5 | 5984 |
| `doom_port` | 8 | 3609 |
| `driver` | 22 | 4258 |
| `generated_install_table` | 3 | 0 |
| `generated_symbol_table` | 1 | 0 |
| `kernel_assembly` | 4 | 681 |
| `kernel_audio` | 14 | 4273 |
| `kernel_core` | 16 | 4370 |
| `kernel_cpu` | 18 | 3236 |
| `kernel_crypto` | 40 | 5641 |
| `kernel_fs` | 27 | 7898 |
| `kernel_gfx` | 29 | 13580 |
| `kernel_gui` | 28 | 12387 |
| `kernel_lang` | 23 | 10960 |
| `kernel_mm` | 7 | 1383 |
| `kernel_network` | 20 | 4201 |
| `kernel_smp` | 14 | 1375 |
| `kernel_tls` | 13 | 5894 |
| `kernel_usb` | 8 | 3239 |
| `kernel_util` | 2 | 693 |
| `project_source` | 4 | 836 |
| `toolchain_contract` | 68 | 140419 |
| `toolchain_core` | 139 | 124275 |
| `toolchain_host_adapter` | 2 | 271 |
| `toolchain_kernel_adapter` | 2 | 660 |
| `user_program` | 3 | 140 |
| `user_runtime_interface` | 1 | 361 |
| `vendored_doom` | 201 | 59771 |

## Supported build roots

| Directory | Root target | Transforms | Include paths |
| --- | --- | ---: | ---: |
| `.` | `all` | 458 | 20 |
| `user` | `all` | 7 | 0 |
| `toolchain` | `all` | 2 | 5 |

## Current output ownership

| Tool interface | Reachable transforms |
| --- | ---: |
| `cupid_assembler` | 7 |
| `cupid_builder` | 466 |
| `cupid_c_compiler` | 251 |
| `cupid_c_contract` | 1 |
| `cupid_disassembler` | 11 |
| `cupid_linker` | 6 |
| `cupid_object` | 201 |
| `make` | 1 |

## Feature inventory

| Feature family | Distinct requirements | Lexical/build occurrences |
| --- | ---: | ---: |
| `asm.addressing` | 6 | 884 |
| `asm.delivery` | 1 | 22 |
| `asm.directive` | 19 | 516 |
| `asm.expression` | 2 | 13 |
| `asm.instruction` | 100 | 2251 |
| `asm.label` | 2 | 267 |
| `asm.output` | 2 | 6 |
| `asm.prefix` | 3 | 9 |
| `asm.preprocessor` | 2 | 5 |
| `asm.register` | 27 | 1849 |
| `asm.relocation` | 1 | 97 |
| `c.control` | 12 | 98678 |
| `c.declaration` | 1 | 38 |
| `c.declarator` | 4 | 3947 |
| `c.expression` | 2 | 6965 |
| `c.extension` | 20 | 433 |
| `c.initializer` | 1 | 668 |
| `c.preprocessor` | 18 | 9398 |
| `c.qualifier` | 2 | 20101 |
| `c.storage` | 4 | 11514 |
| `c.type` | 15 | 66842 |
| `cupid_c.declaration` | 1 | 4 |
| `cupid_c.delivery` | 2 | 141 |
| `cupid_c.directive` | 1 | 1 |
| `cupid_c.expression` | 2 | 4 |
| `cupid_c.extension` | 1 | 9 |
| `cupid_c.output` | 1 | 250 |
| `cupid_c.storage` | 2 | 362 |
| `cupid_c.type` | 12 | 342 |

The JSON companion records stable feature IDs, occurrence counts, files, and representative source locations.

## ABI and object contract

| Property | Required value |
| --- | --- |
| Architecture | `i386` |
| Data model | `ILP32` |
| Endianness | `little` |
| Calling convention | `cdecl` |
| Object interchange | `ELF32 ET_REL` |
| Required relocations | `R_386_32, R_386_PC32` |
| Stack alignment | 16 bytes |

`link.ld` has SHA-256 `7a163098374f67700d6b242753542f8e9b10d9ebefda9246abebb93ac501568a` and uses `ALIGN`, `ASSERT`, `COMMON`, `ENTRY`, `SECTIONS`, `input_section_wildcards`, `location_counter`, `symbol_definitions`.
It is also a declared Make prerequisite.

## Source-driven capability priority

| Rank | Capability | Source evidence |
| ---: | --- | ---: |
| 1 | `host_runnable_toolchain_core` - Establish a host-runnable shared Cupid Toolchain core | 233 |
| 2 | `elf32_relocatable_interchange` - Emit and consume deterministic ELF32 relocatable objects | 253 |
| 3 | `shared_i386_abi_and_instruction_model` - Share one i386 ABI and instruction model | 82 |
| 4 | `cupiddis_object_inspection` - Make CupidDis inspect raw and ELF32 relocatable output | 23 |
| 5 | `cupidasm_source_controls_and_expressions` - Implement the active Cupid ASM directives and expression language | 41 |
| 6 | `cupidasm_encoding_and_raw_parity` - Reach byte parity for boot and trampoline binaries | 29 |
| 7 | `cupidasm_symbols_and_relocations` - Emit ELF32 sections, symbols, and i386 relocations | 17 |
| 8 | `cupidc_preprocessor` - Implement the active C and Cupid C preprocessing contract | 704 |
| 9 | `cupidc_c11_types_initializers_and_abi` - Implement freestanding C11 type, initializer, and cdecl semantics | 821 |
| 10 | `cupidc_platform_extensions` - Implement required GNU attributes and extended inline assembly | 61 |
| 11 | `cupidc_doom_compatibility` - Compile the complete Doom and compatibility cohort | 209 |
| 12 | `cupid_mode_production_and_extensions` - Scale Cupid mode across embedded programs and browser fragments | 416 |

## Source-cohort migration order

| Rank | Cohort step | Files | Rationale |
| ---: | --- | ---: | --- |
| 1 | `toolchain_sources` | 233 | Bootstrap the tools that transfer ownership to every later cohort. |
| 2 | `boot_and_kernel_assembly` | 5 | Keep the four boot and kernel transforms plus the ISO lane fixture CupidASM-owned while retaining NASM only as an optional parity oracle. |
| 3 | `kernel_and_drivers` | 281 | Move foundational strict C before vendored compatibility cohorts. |
| 4 | `doom_and_vendored_c` | 209 | Preserve upstream behavior under a deliberate compatibility mode. |
| 5 | `user_programs` | 4 | Keep the checked-seed CupidC and CupidLD user build reproducible on Linux and Windows, keep the native Windows oracle explicit, then stage its validated executables deliberately. |
| 6 | `embedded_cupid_sources` | 163 | Keep runtime CupidC/CupidASM regression corpora active through the host migration. |

## Unreachable source classification

| Classification | Files |
| --- | ---: |
| `dormant` | 2 |
| `historical_copy` | 7 |
| `host_fixture` | 14 |
| `host_oracle` | 2 |
| `not_reached` | 80 |
| `superseded` | 7 |

An exact content match does not by itself prove semantic duplication; path-sensitive compatibility headers remain removal-blocked.

| Path | Language | Classification | Lines | Evidence |
| --- | --- | --- | ---: | --- |
| `bootstrap/guest/cupidc_guest_linux_contract.cc` | `cupid_c` | `host_fixture` | 284 | Linux syscall fixture for the opt-in toolchain workers |
| `bootstrap/guest/engine_image.cc` | `cupid_c` | `host_fixture` | 81 | external compiler image loader used by the Linux fixed-point test |
| `bootstrap/guest/engine_image.h` | `c_header` | `host_fixture` | 32 | image-plan interface used by the Linux fixed-point test |
| `bootstrap/guest/engine_linux_contract.cc` | `cupid_c` | `host_fixture` | 197 | Linux harness for the opt-in freestanding compiler fixed-point test |
| `bootstrap/guest/selfhost/bad-code.asm` | `assembly` | `not_reached` | 9 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/workdisk/checkout.cc` | `cupid_c` | `not_reached` | 235 | not reachable from the supported Make target or include closure |
| `demos/paint.cc` | `cupid_c` | `superseded` | 610 | superseded_by: `src/apps/bin/paint.cc` |
| `src/apps/bin/browser/gen_css_keywords.h` | `c_header` | `not_reached` | 1326 | not reachable from the supported Make target or include closure |
| `src/apps/bin/browser/gen_css_properties.h` | `c_header` | `not_reached` | 1302 | not reachable from the supported Make target or include closure |
| `src/apps/bin/browser/gen_media_features.h` | `c_header` | `not_reached` | 50 | not reachable from the supported Make target or include closure |
| `src/apps/legacy/build.cup` | `cupid_script` | `not_reached` | 46 | not reachable from the supported Make target or include closure |
| `src/apps/legacy/cupidc.cc` | `cupid_c` | `historical_copy` | 1956 | historical_copy_of: `kernel/lang/cupidc.cc` |
| `src/apps/legacy/cupidc_lex.cc` | `cupid_c` | `historical_copy` | 645 | historical_copy_of: `kernel/lang/cupidc_lex.cc` |
| `src/apps/legacy/cupidc_parse.cc` | `cupid_c` | `historical_copy` | 4104 | historical_copy_of: `kernel/lang/cupidc_parse.cc` |
| `src/apps/legacy/fat16.cc` | `cupid_c` | `historical_copy` | 1464 | historical_copy_of: `kernel/fs/fat16.cc` |
| `src/apps/legacy/fat16_vfs.cc` | `cupid_c` | `historical_copy` | 419 | historical_copy_of: `kernel/fs/fat16_vfs.cc` |
| `src/apps/legacy/kernel.cc` | `cupid_c` | `historical_copy` | 711 | historical_copy_of: `kernel/core/kernel.cc` |
| `src/apps/legacy/old_cc2.cc` | `cupid_c` | `superseded` | 8 | superseded_by: `kernel/lang/cupidc.cc` |
| `src/apps/legacy/old_cc2_single.cc` | `cupid_c` | `superseded` | 8245 | superseded_by: `kernel/lang/cupidc.cc` |
| `src/apps/legacy/terminal_app.cc` | `cupid_c` | `historical_copy` | 318 | historical_copy_of: `kernel/gui/terminal_app.cc` |
| `src/kernel/cpu/simd_intrin.h` | `c_header` | `host_fixture` | 70 | CupidC vector declarations loaded by the frontend and object contracts |
| `src/kernel/gui/legacy/notepad.cc` | `cupid_c` | `superseded` | 5673 | superseded_by: `src/apps/bin/notepad.cc` |
| `src/kernel/gui/legacy/terminal_ansi.cc` | `cupid_c` | `superseded` | 279 | superseded_by: `kernel/gui/ansi.cc` |
| `src/kernel/lang/runtime/cupidc_runtime.cc` | `cupid_c` | `dormant` | 287 | unlinked runtime draft outside the supported build roots |
| `src/kernel/lang/runtime/cupidc_runtime.h` | `c_header` | `dormant` | 67 | private declarations for the unlinked runtime draft |
| `src/kernel/scheduler/legacy/scheduler.cc` | `cupid_c` | `superseded` | 163 | superseded_by: `kernel/core/process.cc` |
| `src/kernel/scheduler/legacy/scheduler.h` | `c_header` | `superseded` | 51 | superseded_by: `kernel/core/process.h` |
| `tests/fixtures/ed/commands.cc` | `cupid_c` | `not_reached` | 77 | not reachable from the supported Make target or include closure |
| `tests/fixtures/kernel/kernel_exec_contract.cc` | `cupid_c` | `host_fixture` | 700 | native kernel behavior fixture compiled by the host test harness |
| `tests/fixtures/kernel/kernel_process_contract.cc` | `cupid_c` | `host_fixture` | 1157 | native kernel behavior fixture compiled by the host test harness |
| `tests/fixtures/kernel/percpu.h` | `c_header` | `not_reached` | 51 | not reachable from the supported Make target or include closure |
| `tests/fixtures/notepad/document.cc` | `cupid_c` | `not_reached` | 93 | not reachable from the supported Make target or include closure |
| `tests/fixtures/usb/usb_ehci_quiescence_contract.cc` | `cupid_c` | `host_fixture` | 242 | native EHCI shutdown fixture compiled by the host test harness |
| `tests/fixtures/usb/usb_interrupt_ownership_contract.cc` | `cupid_c` | `host_fixture` | 58 | native USB behavior fixture compiled by the host test harness |
| `tests/fixtures/usb/usb_msc_lifetime_contract.cc` | `cupid_c` | `host_fixture` | 158 | native USB behavior fixture compiled by the host test harness |
| `tests/fixtures/usb/usb_reconciliation_runtime.cc` | `cupid_c` | `host_fixture` | 736 | native USB behavior fixture compiled by the host test harness |
| `tests/fixtures/usb/usb_uhci_quiescence_contract.cc` | `cupid_c` | `host_fixture` | 152 | native UHCI shutdown fixture compiled by the host test harness |
| `tests/support/windows_i386_oracle.cc` | `cupid_c` | `not_reached` | 197 | not reachable from the supported Make target or include closure |
| `tests/support/windows_i386_stack.S` | `assembly` | `not_reached` | 26 | not reachable from the supported Make target or include closure |
| `toolchain/cupidasm/guest/cupidasm_guest.cc` | `cupid_c` | `not_reached` | 96 | not reachable from the supported Make target or include closure |
| `toolchain/cupidasm/guest/guest_raw_assembly.cc` | `cupid_c` | `not_reached` | 205 | not reachable from the supported Make target or include closure |
| `toolchain/cupidbuild/guest/cupidbuild_guest.cc` | `cupid_c` | `not_reached` | 170 | not reachable from the supported Make target or include closure |
| `toolchain/cupidbuild/guest/cupidbuild_kernel.cc` | `cupid_c` | `not_reached` | 194 | not reachable from the supported Make target or include closure |
| `toolchain/cupidbuild/guest/cupidbuild_project.cc` | `cupid_c` | `not_reached` | 361 | not reachable from the supported Make target or include closure |
| `toolchain/cupidbuild/guest/cupiddisk_guest.cc` | `cupid_c` | `not_reached` | 248 | not reachable from the supported Make target or include closure |
| `toolchain/cupidc/guest/cupidc_bundle.cc` | `cupid_c` | `not_reached` | 112 | not reachable from the supported Make target or include closure |
| `toolchain/cupidc/guest/cupidc_engine.cc` | `cupid_c` | `not_reached` | 39 | not reachable from the supported Make target or include closure |
| `toolchain/cupidc/guest/cupidc_guest.cc` | `cupid_c` | `not_reached` | 255 | not reachable from the supported Make target or include closure |
| `toolchain/cupiddis/guest/cupiddis_guest.cc` | `cupid_c` | `not_reached` | 106 | not reachable from the supported Make target or include closure |
| `toolchain/cupiddis/guest/cupidksyms_guest.cc` | `cupid_c` | `not_reached` | 88 | not reachable from the supported Make target or include closure |
| `toolchain/cupidld/guest/cupidld_guest.cc` | `cupid_c` | `not_reached` | 178 | not reachable from the supported Make target or include closure |
| `toolchain/cupidobj/guest/cupidinstall_guest.cc` | `cupid_c` | `not_reached` | 153 | not reachable from the supported Make target or include closure |
| `toolchain/cupidobj/guest/cupidobj_guest.cc` | `cupid_c` | `not_reached` | 354 | not reachable from the supported Make target or include closure |
| `toolchain/hosted/native-windows/native_utf8.cc` | `cupid_c` | `not_reached` | 375 | not reachable from the supported Make target or include closure |
| `toolchain/hosted/native-windows/native_utf8_entry.cc` | `cupid_c` | `not_reached` | 37 | not reachable from the supported Make target or include closure |
| `toolchain/shared/guest/guest_job.cc` | `cupid_c` | `not_reached` | 442 | not reachable from the supported Make target or include closure |
| `toolchain/tests/bootstrap/artifact_size_policy_contract.cc` | `cupid_c` | `not_reached` | 105 | not reachable from the supported Make target or include closure |
| `toolchain/tests/bootstrap/seed_manifest_iso_profile_contract.cc` | `cupid_c` | `not_reached` | 143 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_artifact_allocation_contract.cc` | `cupid_c` | `not_reached` | 141 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_artifact_race_contract.cc` | `cupid_c` | `not_reached` | 71 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_candidate_extent_contract.cc` | `cupid_c` | `not_reached` | 507 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_jpeg_contract.cc` | `cupid_c` | `not_reached` | 478 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_previous_output_contract.cc` | `cupid_c` | `not_reached` | 307 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/artifacts/cupidbuild_user_elf_contract.cc` | `cupid_c` | `not_reached` | 172 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/disk/cupidbuild_disk_input_discovery_contract.cc` | `cupid_c` | `not_reached` | 307 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_frozen_stream_contract.cc` | `cupid_c` | `not_reached` | 190 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_hash_workload.cc` | `cupid_c` | `not_reached` | 25 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_host_runner_contract.cc` | `cupid_c` | `not_reached` | 1347 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_observer_batch_contract.cc` | `cupid_c` | `not_reached` | 92 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_observer_directory_snapshot_contract.cc` | `cupid_c` | `not_reached` | 318 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_observer_kind_contract.cc` | `cupid_c` | `not_reached` | 187 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_snapshot_blocks_contract.cc` | `cupid_c` | `not_reached` | 212 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/host/cupidbuild_stream_contract.cc` | `cupid_c` | `not_reached` | 152 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/iso/cupidbuild_iso_capture_contract.cc` | `cupid_c` | `not_reached` | 224 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/iso/cupidbuild_iso_image_contract.cc` | `cupid_c` | `not_reached` | 189 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/iso/cupidbuild_iso_inventory_contract.cc` | `cupid_c` | `not_reached` | 75 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild/iso/cupidbuild_iso_publication_contract.cc` | `cupid_c` | `not_reached` | 92 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_flexible_array_runtime.cc` | `cupid_c` | `not_reached` | 102 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_frame_load_runtime.cc` | `cupid_c` | `not_reached` | 91 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_mixed_wide_mutation_runtime.cc` | `cupid_c` | `not_reached` | 209 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_rotate_call_runtime.cc` | `cupid_c` | `not_reached` | 142 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_rotate_leaf_runtime.cc` | `cupid_c` | `not_reached` | 88 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_stack_transfer_entry_contract.cc` | `cupid_c` | `not_reached` | 141 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_stack_transfer_runtime.cc` | `cupid_c` | `not_reached` | 226 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc/runtime/cupidc_wide_pointer_runtime.cc` | `cupid_c` | `not_reached` | 110 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupiddis/cupiddis_kernel_adapter_contract.cc` | `cupid_c` | `host_oracle` | 642 | native public kernel-adapter contract outside production build roots |
| `toolchain/tests/cupidobj/cupidobj_disk_stream_contract.cc` | `cupid_c` | `not_reached` | 539 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_fgets_contract.cc` | `cupid_c` | `not_reached` | 134 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_heap_density_contract.cc` | `cupid_c` | `not_reached` | 210 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_heap_fault_contract.cc` | `cupid_c` | `not_reached` | 151 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_heap_thread_contract.cc` | `cupid_c` | `not_reached` | 179 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_putchar_contract.cc` | `cupid_c` | `not_reached` | 40 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_strtoull_contract.cc` | `cupid_c` | `not_reached` | 70 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_update_modes_contract.cc` | `cupid_c` | `not_reached` | 69 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/runtime/hosted_wide_file_contract.cc` | `cupid_c` | `not_reached` | 152 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/windows/hosted_windows_thread_contract.cc` | `cupid_c` | `not_reached` | 133 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/windows/hosted_windows_thread_exit.asm` | `assembly` | `not_reached` | 45 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/windows/windows_long_path_contract.cc` | `cupid_c` | `not_reached` | 293 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/windows/windows_utf8_contract.cc` | `cupid_c` | `not_reached` | 388 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted/windows/windows_utf8_entry_contract.cc` | `cupid_c` | `not_reached` | 44 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/abi/user_abi_allocation_probe.cc` | `cupid_c` | `host_fixture` | 62 | native syscall ABI allocation-failure probe compiled by the host test harness |
| `toolchain/tests/shared/abi/user_abi_observer_probe.cc` | `cupid_c` | `host_fixture` | 49 | native syscall ABI observer-failure probe compiled by the host test harness |
| `toolchain/tests/shared/elf32/elf32_oracle.cc` | `cupid_c` | `host_oracle` | 16 | optional host compiler input for ELF32 reader comparison |
| `toolchain/tests/shared/paths/native_utf8_argv_contract.cc` | `cupid_c` | `not_reached` | 17 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/paths/native_utf8_fault_contract.cc` | `cupid_c` | `not_reached` | 211 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/paths/path_encoding_contract.cc` | `cupid_c` | `not_reached` | 166 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/disk_image_contract.cc` | `cupid_c` | `not_reached` | 150 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/disk_stage_contract.cc` | `cupid_c` | `not_reached` | 216 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/fat16_allocation_contract.cc` | `cupid_c` | `not_reached` | 300 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/fat16_names_contract.cc` | `cupid_c` | `not_reached` | 95 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/fat16_stage_contract.cc` | `cupid_c` | `not_reached` | 164 | not reachable from the supported Make target or include closure |
| `toolchain/tests/shared/storage/iso_fixture_bundle_contract.cc` | `cupid_c` | `not_reached` | 253 | not reachable from the supported Make target or include closure |

## Audit contracts

| Contract | Status | Detail |
| --- | --- | --- |
| `assembly_source_ownership` | `pass` | 41 active assembly sources; 41 CupidASM-owned; 12 Toolchain startup; 0 other-owned; 0 ownerless; 0 explicit host-only classifications |
| `bootstrap_artifact_coverage` | `pass` | 443 linked objects; 450 declared artifacts; 0 missing |
| `c_preprocessor_conditionals` | `pass` | 552 conditional expressions (523 #if, 29 #elif); 68 normalized expressions; 71 directive/expression pairs |
| `c_preprocessor_cupid_exe` | `pass` | 1 Cupid #exe blocks (1 #, 0 %:); max conditional depth 0 |
| `c_preprocessor_include_operands` | `pass` | 2940 C include operands (2571 quoted, 369 angle, 0 pp-token); 858 source files; max conditional depth 2 |
| `c_preprocessor_line_directives` | `pass` | 0 named #line directives (0 direct, 0 pp-token; 0 filename); 0 numeric markers; 858 source files; max conditional depth 0 |
| `c_preprocessor_pragmas` | `pass` | 6 pragmas (2 once, 2 pack pushes, 2 pack pops); pack balanced: yes; max pack depth 1 |
| `c_preprocessor_translation_units` | `pass` | 469 tracked + 4 generated translation units (KERNEL_I386=160, DOOM_COMPAT_I386=3, DOOM_TREE_I386=80, USER_I386=3, FREESTANDING_I386=1, CUPID_RUNTIME=108, HOSTED_TOOLCHAIN_64=0, HOSTED_KERNEL_BRIDGE_64=0, HOSTED_I386_LINUX=96, HOSTED_I386_WINDOWS=9, HOSTED_I386_KERNEL_BRIDGE=2, HOSTED_I386_LINUX_GNU=3, HOSTED_I386_WINDOWS_UTF8=1, HOSTED_I386_WINDOWS_PUBLICATION=1, HOSTED_I386_WINDOWS_BUILD=1, HOSTED_I386_WINDOWS_UTF8_GNU=1); 26 include-only, 7 non-root headers; 0 hosted deferred (0 external, 0 hermetic) |
| `c_source_ownership` | `pass` | 0 tracked .c sources; 0 active; 0 owned by CupidC; 0 unreachable; 581 tracked .cc sources; 481 active with independent CupidC evidence; 100 unreachable |
| `cupid_toolchain_fixed_point` | `pass` | 44 tool C sources (43 strict, 1 GNU); 6 tools (cupidasm=8, cupiddis=8, cupidld=7, cupidobj=8, cupidc=12, cupidbuild=30); 44 C objects and 1 startup object compared across stages; 6 tool images; 73 success and 66 failure cases; i386-linux |

## Interpretation limits

- Feature occurrences are comment/string-masked lexical evidence, not a substitute for a compiler AST or executed semantic tests.
- Include reachability follows checked Make include paths, forced includes, quoted/angle C includes, and `%include`; the conditional contract records normalized source expressions while evaluation remains a compiler-contract responsibility.
- Named `#line` pp-token operands are classified before macro expansion; the CupidC corpus harness owns expansion and semantic validation.
- Relocation kinds and ABI values are required interchange contracts; per-object relocation counts are recorded in the chronological bootstrap log.
- `not_reached` means absent from the supported roots recorded above, not automatically safe to delete.

