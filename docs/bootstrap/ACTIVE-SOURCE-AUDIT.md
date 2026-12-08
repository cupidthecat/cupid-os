# Active build and source audit

This file is generated deterministically by `tools/build_graph_audit.py` from the supported Make graph and source tree.

## Scope

- Root Make target: `all`
- Supplemental builds: `user:all`, `toolchain:all`
- Active source inputs: 841
- Unreachable source-like files: 113
- Reachable output transforms: 457
- Distinct feature requirements: 261
- Make conditionals use the canonical `OS=Windows_NT` graph and the C locale fixes wildcard order on every host. Direct Linux build tests cover the Linux execution branch.
- The `TempleOS/` reference tree is excluded.
- Source and control-file SHA-256 values use canonical LF text bytes.

Generated C translation units are recorded as reachable build inputs but have no source hash or lexical features; their content is owned by the recorded generator transform.

## Active language inputs

| Language | Files |
| --- | ---: |
| `assembly` | 40 |
| `c_header` | 362 |
| `cupid_c` | 439 |

## Source cohorts

| Cohort | Files | Checked-source lines |
| --- | ---: | ---: |
| `boot_assembly` | 1 | 298 |
| `cupid_asm_demo` | 22 | 1470 |
| `cupid_c_browser_fragment` | 24 | 19538 |
| `cupid_c_program` | 108 | 22477 |
| `cupid_c_runtime_header` | 4 | 731 |
| `cupidasm` | 7 | 10320 |
| `cupidc` | 8 | 20977 |
| `cupiddis` | 5 | 5949 |
| `doom_port` | 9 | 3712 |
| `driver` | 22 | 4299 |
| `generated_install_table` | 3 | 0 |
| `generated_symbol_table` | 1 | 0 |
| `kernel_assembly` | 3 | 536 |
| `kernel_audio` | 14 | 4254 |
| `kernel_core` | 17 | 4329 |
| `kernel_cpu` | 19 | 3230 |
| `kernel_crypto` | 40 | 5431 |
| `kernel_fs` | 27 | 8043 |
| `kernel_gfx` | 29 | 14225 |
| `kernel_gui` | 28 | 12512 |
| `kernel_lang` | 20 | 11162 |
| `kernel_mm` | 7 | 1345 |
| `kernel_network` | 20 | 4057 |
| `kernel_smp` | 14 | 1324 |
| `kernel_tls` | 13 | 5864 |
| `kernel_usb` | 8 | 3170 |
| `kernel_util` | 2 | 692 |
| `project_source` | 1 | 5 |
| `toolchain_contract` | 25 | 138627 |
| `toolchain_core` | 131 | 122479 |
| `toolchain_host_adapter` | 2 | 255 |
| `toolchain_kernel_adapter` | 2 | 579 |
| `user_program` | 3 | 139 |
| `user_runtime_interface` | 1 | 360 |
| `vendored_doom` | 201 | 59645 |

## Supported build roots

| Directory | Root target | Transforms | Include paths |
| --- | --- | ---: | ---: |
| `.` | `all` | 448 | 20 |
| `user` | `all` | 7 | 0 |
| `toolchain` | `all` | 2 | 5 |

## Current output ownership

| Tool interface | Reachable transforms |
| --- | ---: |
| `cupid_assembler` | 7 |
| `cupid_builder` | 457 |
| `cupid_c_compiler` | 247 |
| `cupid_c_contract` | 1 |
| `cupid_disassembler` | 11 |
| `cupid_linker` | 6 |
| `cupid_object` | 196 |
| `host_python` | 1 |

## Feature inventory

| Feature family | Distinct requirements | Lexical/build occurrences |
| --- | ---: | ---: |
| `asm.addressing` | 6 | 846 |
| `asm.delivery` | 1 | 22 |
| `asm.directive` | 19 | 511 |
| `asm.expression` | 2 | 13 |
| `asm.instruction` | 96 | 2132 |
| `asm.label` | 2 | 260 |
| `asm.output` | 2 | 6 |
| `asm.prefix` | 2 | 6 |
| `asm.preprocessor` | 2 | 5 |
| `asm.register` | 27 | 1679 |
| `asm.relocation` | 1 | 97 |
| `c.control` | 12 | 98771 |
| `c.declaration` | 1 | 38 |
| `c.declarator` | 4 | 3932 |
| `c.expression` | 2 | 6928 |
| `c.extension` | 20 | 433 |
| `c.initializer` | 1 | 664 |
| `c.preprocessor` | 18 | 9093 |
| `c.qualifier` | 2 | 19619 |
| `c.storage` | 4 | 11741 |
| `c.type` | 15 | 66159 |
| `cupid_c.declaration` | 1 | 4 |
| `cupid_c.delivery` | 2 | 136 |
| `cupid_c.directive` | 1 | 1 |
| `cupid_c.expression` | 2 | 4 |
| `cupid_c.extension` | 1 | 9 |
| `cupid_c.output` | 1 | 246 |
| `cupid_c.storage` | 2 | 362 |
| `cupid_c.type` | 12 | 338 |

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

`link.ld` has SHA-256 `69da6839c814f7d5b3d166c531184ebb7c35757f5523d4b4d2db37d9123678fe` and uses `ALIGN`, `ASSERT`, `COMMON`, `ENTRY`, `SECTIONS`, `input_section_wildcards`, `location_counter`, `symbol_definitions`.
It is also a declared Make prerequisite.

## Source-driven capability priority

| Rank | Capability | Source evidence |
| ---: | --- | ---: |
| 1 | `host_runnable_toolchain_core` - Establish a host-runnable shared Cupid Toolchain core | 180 |
| 2 | `elf32_relocatable_interchange` - Emit and consume deterministic ELF32 relocatable objects | 249 |
| 3 | `shared_i386_abi_and_instruction_model` - Share one i386 ABI and instruction model | 81 |
| 4 | `cupiddis_object_inspection` - Make CupidDis inspect raw and ELF32 relocatable output | 23 |
| 5 | `cupidasm_source_controls_and_expressions` - Implement the active Cupid ASM directives and expression language | 40 |
| 6 | `cupidasm_encoding_and_raw_parity` - Reach byte parity for boot and trampoline binaries | 28 |
| 7 | `cupidasm_symbols_and_relocations` - Emit ELF32 sections, symbols, and i386 relocations | 16 |
| 8 | `cupidc_preprocessor` - Implement the active C and Cupid C preprocessing contract | 648 |
| 9 | `cupidc_c11_types_initializers_and_abi` - Implement freestanding C11 type, initializer, and cdecl semantics | 760 |
| 10 | `cupidc_platform_extensions` - Implement required GNU attributes and extended inline assembly | 61 |
| 11 | `cupidc_doom_compatibility` - Compile the complete Doom and compatibility cohort | 210 |
| 12 | `cupid_mode_production_and_extensions` - Scale Cupid mode across embedded programs and browser fragments | 386 |

## Source-cohort migration order

| Rank | Cohort step | Files | Rationale |
| ---: | --- | ---: | --- |
| 1 | `toolchain_sources` | 180 | Bootstrap the tools that transfer ownership to every later cohort. |
| 2 | `boot_and_kernel_assembly` | 4 | Keep the four boot and kernel transforms plus the ISO lane fixture CupidASM-owned while retaining NASM only as an optional parity oracle. |
| 3 | `kernel_and_drivers` | 280 | Move foundational strict C before vendored compatibility cohorts. |
| 4 | `doom_and_vendored_c` | 210 | Preserve upstream behavior under a deliberate compatibility mode. |
| 5 | `user_programs` | 4 | Keep the checked-seed CupidC and CupidLD user build reproducible on Linux and Windows, keep the native Windows oracle explicit, then stage its validated executables deliberately. |
| 6 | `embedded_cupid_sources` | 158 | Keep runtime CupidC/CupidASM regression corpora active through the host migration. |

## Unreachable source classification

| Classification | Files |
| --- | ---: |
| `dormant` | 1 |
| `explicitly_excluded` | 2 |
| `historical_copy` | 7 |
| `host_fixture` | 13 |
| `host_oracle` | 2 |
| `not_reached` | 84 |
| `superseded` | 4 |

An exact content match does not by itself prove semantic duplication; path-sensitive compatibility headers remain removal-blocked.

| Path | Language | Classification | Lines | Evidence |
| --- | --- | --- | ---: | --- |
| `bin/browser/gen_css_keywords.h` | `c_header` | `not_reached` | 1326 | not reachable from the supported Make target or include closure |
| `bin/browser/gen_css_properties.h` | `c_header` | `not_reached` | 1302 | not reachable from the supported Make target or include closure |
| `bin/browser/gen_media_features.h` | `c_header` | `not_reached` | 50 | not reachable from the supported Make target or include closure |
| `bin/build.cup` | `cupid_script` | `not_reached` | 46 | not reachable from the supported Make target or include closure |
| `bin/legacy/cupidc.cc` | `cupid_c` | `historical_copy` | 1959 | historical_copy_of: `kernel/lang/cupidc.cc` |
| `bin/legacy/cupidc_lex.cc` | `cupid_c` | `historical_copy` | 647 | historical_copy_of: `kernel/lang/cupidc_lex.cc` |
| `bin/legacy/cupidc_parse.cc` | `cupid_c` | `historical_copy` | 4111 | historical_copy_of: `kernel/lang/cupidc_parse.cc` |
| `bin/legacy/fat16.cc` | `cupid_c` | `historical_copy` | 1468 | historical_copy_of: `kernel/fs/fat16.cc` |
| `bin/legacy/fat16_vfs.cc` | `cupid_c` | `historical_copy` | 423 | historical_copy_of: `kernel/fs/fat16_vfs.cc` |
| `bin/legacy/kernel.cc` | `cupid_c` | `historical_copy` | 719 | historical_copy_of: `kernel/core/kernel.cc` |
| `bin/legacy/terminal_app.cc` | `cupid_c` | `historical_copy` | 318 | historical_copy_of: `kernel/gui/terminal_app.cc` |
| `bin/old_cc2.cc` | `cupid_c` | `explicitly_excluded` | 2 | listed in a Make filter-out expression |
| `bin/old_cc2_single.cc` | `cupid_c` | `explicitly_excluded` | 8238 | listed in a Make filter-out expression |
| `bootstrap/guest/cupidasm_guest.cc` | `cupid_c` | `not_reached` | 93 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidbuild_guest.cc` | `cupid_c` | `not_reached` | 166 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidbuild_kernel.cc` | `cupid_c` | `not_reached` | 190 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidbuild_project.cc` | `cupid_c` | `not_reached` | 357 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_bundle.cc` | `cupid_c` | `not_reached` | 108 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_bundle.h` | `c_header` | `not_reached` | 16 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_engine.cc` | `cupid_c` | `not_reached` | 35 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_engine.h` | `c_header` | `not_reached` | 27 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_guest.cc` | `cupid_c` | `not_reached` | 251 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidc_guest_linux_contract.cc` | `cupid_c` | `host_fixture` | 280 | Linux syscall fixture for the opt-in toolchain workers |
| `bootstrap/guest/cupiddis_guest.cc` | `cupid_c` | `not_reached` | 103 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupiddisk_guest.cc` | `cupid_c` | `not_reached` | 244 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidinstall_guest.cc` | `cupid_c` | `not_reached` | 150 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidksyms_guest.cc` | `cupid_c` | `not_reached` | 85 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidld_guest.cc` | `cupid_c` | `not_reached` | 174 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/cupidobj_guest.cc` | `cupid_c` | `not_reached` | 345 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/engine_image.cc` | `cupid_c` | `host_fixture` | 77 | external compiler image loader used by the Linux fixed-point test |
| `bootstrap/guest/engine_image.h` | `c_header` | `host_fixture` | 28 | image-plan interface used by the Linux fixed-point test |
| `bootstrap/guest/engine_linux_contract.cc` | `cupid_c` | `host_fixture` | 193 | Linux harness for the opt-in freestanding compiler fixed-point test |
| `bootstrap/guest/guest_build.h` | `c_header` | `not_reached` | 36 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/guest_job.cc` | `cupid_c` | `not_reached` | 363 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/guest_job.h` | `c_header` | `not_reached` | 78 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/guest_raw_assembly.cc` | `cupid_c` | `not_reached` | 201 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/selfhost/bad-code.asm` | `assembly` | `not_reached` | 3 | not reachable from the supported Make target or include closure |
| `bootstrap/guest/workdisk/checkout.cc` | `cupid_c` | `not_reached` | 230 | not reachable from the supported Make target or include closure |
| `demos/paint.cc` | `cupid_c` | `superseded` | 629 | superseded_by: `bin/paint.cc` |
| `kernel/core/scheduler.cc` | `cupid_c` | `superseded` | 154 | superseded_by: `kernel/core/process.cc` |
| `kernel/gui/notepad.cc` | `cupid_c` | `superseded` | 5683 | superseded_by: `bin/notepad.cc` |
| `kernel/gui/terminal_ansi.cc` | `cupid_c` | `superseded` | 285 | superseded_by: `kernel/gui/ansi.cc` |
| `kernel/lang/cupidc_runtime.cc` | `cupid_c` | `dormant` | 284 | unlinked runtime draft outside the supported build roots |
| `tests/fixtures/ed/commands.cc` | `cupid_c` | `not_reached` | 68 | not reachable from the supported Make target or include closure |
| `tests/fixtures/notepad/document.cc` | `cupid_c` | `not_reached` | 85 | not reachable from the supported Make target or include closure |
| `tests/kernel_contract_support/percpu.h` | `c_header` | `not_reached` | 43 | not reachable from the supported Make target or include closure |
| `tests/kernel_exec_contract.cc` | `cupid_c` | `host_fixture` | 691 | native kernel behavior fixture compiled by the host test harness |
| `tests/kernel_process_contract.cc` | `cupid_c` | `host_fixture` | 1148 | native kernel behavior fixture compiled by the host test harness |
| `tests/support/windows_i386_oracle.cc` | `cupid_c` | `not_reached` | 189 | not reachable from the supported Make target or include closure |
| `tests/support/windows_i386_stack.S` | `assembly` | `not_reached` | 19 | not reachable from the supported Make target or include closure |
| `tests/usb_ehci_quiescence_contract.cc` | `cupid_c` | `host_fixture` | 234 | native EHCI shutdown fixture compiled by the host test harness |
| `tests/usb_interrupt_ownership_contract.cc` | `cupid_c` | `host_fixture` | 50 | native USB behavior fixture compiled by the host test harness |
| `tests/usb_msc_lifetime_contract.cc` | `cupid_c` | `host_fixture` | 150 | native USB behavior fixture compiled by the host test harness |
| `tests/usb_reconciliation_runtime.cc` | `cupid_c` | `host_fixture` | 728 | native USB behavior fixture compiled by the host test harness |
| `tests/usb_uhci_quiescence_contract.cc` | `cupid_c` | `host_fixture` | 144 | native UHCI shutdown fixture compiled by the host test harness |
| `toolchain/native_utf8.cc` | `cupid_c` | `not_reached` | 367 | not reachable from the supported Make target or include closure |
| `toolchain/native_utf8_entry.cc` | `cupid_c` | `not_reached` | 28 | not reachable from the supported Make target or include closure |
| `toolchain/tests/artifact_size_policy_contract.cc` | `cupid_c` | `not_reached` | 97 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_artifact_allocation_contract.cc` | `cupid_c` | `not_reached` | 134 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_artifact_race_contract.cc` | `cupid_c` | `not_reached` | 63 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_candidate_extent_contract.cc` | `cupid_c` | `not_reached` | 499 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_disk_input_discovery_contract.cc` | `cupid_c` | `not_reached` | 299 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_frozen_stream_contract.cc` | `cupid_c` | `not_reached` | 182 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_hash_workload.cc` | `cupid_c` | `not_reached` | 17 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_host_runner_contract.cc` | `cupid_c` | `not_reached` | 1339 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_iso_capture_contract.cc` | `cupid_c` | `not_reached` | 216 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_iso_image_contract.cc` | `cupid_c` | `not_reached` | 181 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_iso_inventory_contract.cc` | `cupid_c` | `not_reached` | 67 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_iso_publication_contract.cc` | `cupid_c` | `not_reached` | 84 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_jpeg_contract.cc` | `cupid_c` | `not_reached` | 470 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_observer_batch_contract.cc` | `cupid_c` | `not_reached` | 84 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_observer_directory_snapshot_contract.cc` | `cupid_c` | `not_reached` | 310 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_observer_kind_contract.cc` | `cupid_c` | `not_reached` | 179 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_previous_output_contract.cc` | `cupid_c` | `not_reached` | 299 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_snapshot_blocks_contract.cc` | `cupid_c` | `not_reached` | 204 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_stream_contract.cc` | `cupid_c` | `not_reached` | 144 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidbuild_user_elf_contract.cc` | `cupid_c` | `not_reached` | 165 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_flexible_array_runtime.cc` | `cupid_c` | `not_reached` | 95 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_frame_load_runtime.cc` | `cupid_c` | `not_reached` | 83 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_mixed_wide_mutation_runtime.cc` | `cupid_c` | `not_reached` | 201 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_rotate_call_runtime.cc` | `cupid_c` | `not_reached` | 134 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_rotate_leaf_runtime.cc` | `cupid_c` | `not_reached` | 80 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_stack_transfer_entry_contract.cc` | `cupid_c` | `not_reached` | 135 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_stack_transfer_runtime.cc` | `cupid_c` | `not_reached` | 218 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupidc_wide_pointer_runtime.cc` | `cupid_c` | `not_reached` | 102 | not reachable from the supported Make target or include closure |
| `toolchain/tests/cupiddis_kernel_adapter_contract.cc` | `cupid_c` | `host_oracle` | 634 | native public kernel-adapter contract outside production build roots |
| `toolchain/tests/cupidobj_disk_stream_contract.cc` | `cupid_c` | `not_reached` | 531 | not reachable from the supported Make target or include closure |
| `toolchain/tests/disk_image_contract.cc` | `cupid_c` | `not_reached` | 142 | not reachable from the supported Make target or include closure |
| `toolchain/tests/disk_stage_contract.cc` | `cupid_c` | `not_reached` | 208 | not reachable from the supported Make target or include closure |
| `toolchain/tests/elf32_oracle.cc` | `cupid_c` | `host_oracle` | 8 | optional host compiler input for ELF32 reader comparison |
| `toolchain/tests/fat16_allocation_contract.cc` | `cupid_c` | `not_reached` | 297 | not reachable from the supported Make target or include closure |
| `toolchain/tests/fat16_names_contract.cc` | `cupid_c` | `not_reached` | 87 | not reachable from the supported Make target or include closure |
| `toolchain/tests/fat16_stage_contract.cc` | `cupid_c` | `not_reached` | 156 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_fgets_contract.cc` | `cupid_c` | `not_reached` | 126 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_heap_density_contract.cc` | `cupid_c` | `not_reached` | 203 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_heap_fault_contract.cc` | `cupid_c` | `not_reached` | 143 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_heap_thread_contract.cc` | `cupid_c` | `not_reached` | 171 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_putchar_contract.cc` | `cupid_c` | `not_reached` | 33 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_strtoull_contract.cc` | `cupid_c` | `not_reached` | 62 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_update_modes_contract.cc` | `cupid_c` | `not_reached` | 61 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_wide_file_contract.cc` | `cupid_c` | `not_reached` | 144 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_windows_thread_contract.cc` | `cupid_c` | `not_reached` | 125 | not reachable from the supported Make target or include closure |
| `toolchain/tests/hosted_windows_thread_exit.asm` | `assembly` | `not_reached` | 38 | not reachable from the supported Make target or include closure |
| `toolchain/tests/iso_fixture_bundle_contract.cc` | `cupid_c` | `not_reached` | 245 | not reachable from the supported Make target or include closure |
| `toolchain/tests/native_utf8_argv_contract.cc` | `cupid_c` | `not_reached` | 9 | not reachable from the supported Make target or include closure |
| `toolchain/tests/native_utf8_fault_contract.cc` | `cupid_c` | `not_reached` | 202 | not reachable from the supported Make target or include closure |
| `toolchain/tests/path_encoding_contract.cc` | `cupid_c` | `not_reached` | 158 | not reachable from the supported Make target or include closure |
| `toolchain/tests/seed_manifest_iso_profile_contract.cc` | `cupid_c` | `not_reached` | 135 | not reachable from the supported Make target or include closure |
| `toolchain/tests/user_abi_allocation_probe.cc` | `cupid_c` | `host_fixture` | 54 | native syscall ABI allocation-failure probe compiled by the host test harness |
| `toolchain/tests/user_abi_observer_probe.cc` | `cupid_c` | `host_fixture` | 41 | native syscall ABI observer-failure probe compiled by the host test harness |
| `toolchain/tests/windows_long_path_contract.cc` | `cupid_c` | `not_reached` | 286 | not reachable from the supported Make target or include closure |
| `toolchain/tests/windows_utf8_contract.cc` | `cupid_c` | `not_reached` | 380 | not reachable from the supported Make target or include closure |
| `toolchain/tests/windows_utf8_entry_contract.cc` | `cupid_c` | `not_reached` | 36 | not reachable from the supported Make target or include closure |

## Audit contracts

| Contract | Status | Detail |
| --- | --- | --- |
| `assembly_source_ownership` | `pass` | 40 active assembly sources; 40 CupidASM-owned; 12 Toolchain startup; 0 other-owned; 0 ownerless; 0 explicit host-only classifications |
| `bootstrap_artifact_coverage` | `pass` | 434 linked objects; 441 declared artifacts; 0 missing |
| `c_preprocessor_conditionals` | `pass` | 552 conditional expressions (523 #if, 29 #elif); 68 normalized expressions; 71 directive/expression pairs |
| `c_preprocessor_cupid_exe` | `pass` | 1 Cupid #exe blocks (1 #, 0 %:); max conditional depth 0 |
| `c_preprocessor_include_operands` | `pass` | 2727 C include operands (2376 quoted, 351 angle, 0 pp-token); 797 source files; max conditional depth 2 |
| `c_preprocessor_line_directives` | `pass` | 0 named #line directives (0 direct, 0 pp-token; 0 filename); 0 numeric markers; 797 source files; max conditional depth 0 |
| `c_preprocessor_pragmas` | `pass` | 6 pragmas (2 once, 2 pack pushes, 2 pack pops); pack balanced: yes; max pack depth 1 |
| `c_preprocessor_translation_units` | `pass` | 429 tracked + 4 generated translation units (KERNEL_I386=156, DOOM_COMPAT_I386=3, DOOM_TREE_I386=80, USER_I386=3, FREESTANDING_I386=1, CUPID_RUNTIME=108, HOSTED_TOOLCHAIN_64=0, HOSTED_KERNEL_BRIDGE_64=0, HOSTED_I386_LINUX=60, HOSTED_I386_WINDOWS=9, HOSTED_I386_KERNEL_BRIDGE=2, HOSTED_I386_LINUX_GNU=3, HOSTED_I386_WINDOWS_UTF8=1, HOSTED_I386_WINDOWS_PUBLICATION=1, HOSTED_I386_WINDOWS_BUILD=1, HOSTED_I386_WINDOWS_UTF8_GNU=1); 24 include-only, 4 non-root headers; 0 hosted deferred (0 external, 0 hermetic) |
| `c_source_ownership` | `pass` | 0 tracked .c sources; 0 active; 0 owned by CupidC; 0 unreachable; 535 tracked .cc sources; 435 active with independent CupidC evidence; 100 unreachable |
| `cupid_toolchain_fixed_point` | `pass` | 44 tool C sources (43 strict, 1 GNU); 6 tools (cupidasm=8, cupiddis=8, cupidld=7, cupidobj=8, cupidc=12, cupidbuild=30); 44 C objects and 1 startup object compared across stages; 6 tool images; 73 success and 66 failure cases; i386-linux |

## Interpretation limits

- Feature occurrences are comment/string-masked lexical evidence, not a substitute for a compiler AST or executed semantic tests.
- Include reachability follows checked Make include paths, forced includes, quoted/angle C includes, and `%include`; the conditional contract records normalized source expressions while evaluation remains a compiler-contract responsibility.
- Named `#line` pp-token operands are classified before macro expansion; the CupidC corpus harness owns expansion and semantic validation.
- Relocation kinds and ABI values are required interchange contracts; per-object relocation counts are recorded in the chronological bootstrap log.
- `not_reached` means absent from the supported roots recorded above, not automatically safe to delete.

