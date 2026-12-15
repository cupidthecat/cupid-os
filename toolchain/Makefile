# Native comparison tools can build from the checkout without a seed view.
BUILD_DIR ?= build
native-names := cupidc cupidasm cupiddis cupidld cupidobj cupidbuild
native-goals := native-tools $(BUILD_DIR)/%.o $(BUILD_DIR)/%-contract $(BUILD_DIR)/%-contract.exe \
	$(addprefix $(BUILD_DIR)/,$(native-names) $(addsuffix .exe,$(native-names)))
checkout := $(wildcard shared/ctool.cc)
stage-goals := $(filter-out $(native-goals),$(or $(MAKECMDGOALS),all))
ifneq ($(and $(checkout),$(stage-goals)),)
ENTRY_ROOT := ..
ENTRY_ARGS := -C toolchain
ENTRY_DEFAULT := all
include $(ENTRY_ROOT)/bootstrap/host/entry.mk
else
.SUFFIXES:

ifeq ($(OS),Windows_NT)
PYTHON ?= python
ifeq ($(origin CC),default)
CC := clang
endif
EXE := .exe
# LLD's default PE/COFF timestamp changes on every link. Keep /Brepro
# link-only: Clang rejects an unused -Wl option on compile steps under -Werror.
HOST_REPRO_LDFLAGS ?= -Wl,/Brepro
CUPIDBUILD_HOST_LIBS ?= -lntdll
TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST ?= \
	bootstrap/seeds/i386-windows/manifest.json
TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX := exe
else
PYTHON ?= python3
ifeq ($(origin CC),default)
CC := gcc
endif
EXE :=
HOST_REPRO_LDFLAGS ?=
CUPIDBUILD_HOST_LIBS ?=
TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST ?= \
	bootstrap/seeds/i386-linux/manifest.json
TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX := elf
endif

CONTRACT_DIR := $(BUILD_DIR)/cupidc-contracts
CONTRACT_MANIFEST := $(CONTRACT_DIR)/manifest.json
# SDK executables use the Linux i386 ABI. Windows starts the same recipe in WSL.
ifeq ($(OS),Windows_NT)
# 32-bit GNU Make sees the 64-bit Windows tools through Sysnative.
WSL := $(if $(wildcard $(SystemRoot)/Sysnative/wsl.exe),$(SystemRoot)/Sysnative/wsl.exe,wsl.exe)
SDK_MAKE := $(WSL) --exec make
else
SDK_MAKE := $(MAKE)
endif
SDK_DRIVER := ../bootstrap/host/Makefile ../bootstrap/host/blocks.asm ../bootstrap/host/driver.cc ../bootstrap/host/layout.cc \
	../bootstrap/host/entry.mk ../bootstrap/host/source-paths.txt ../bootstrap/host/extra-files.txt \
	../bootstrap/host/inputs.inc ../bootstrap/host/generations.inc ../bootstrap/host/sdk.inc \
	cupidbuild/observed_file.cc cupidbuild/observed_file.h \
	cupidbuild/object_receipt.cc cupidbuild/object_receipt.h
CONTRACT_RUN := $(PYTHON) ../tools/cupidc_toolchain_contracts.py run \
	--root .. --executable
TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY := \
	../$(dir $(TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST))
TOOLCHAIN_MANIFEST_EXECUTION_INPUTS := \
	../$(TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupidasm.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupidc.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupiddis.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupidld.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupidobj.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX) \
	$(TOOLCHAIN_MANIFEST_EXECUTION_DIRECTORY)cupidbuild.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX)
TOOLCHAIN_MANIFEST_PUBLICATION_SEED_INPUTS := \
	../bootstrap/seeds/i386-linux/manifest.json \
	../bootstrap/seeds/i386-linux/cupidasm.elf \
	../bootstrap/seeds/i386-linux/cupidc.elf \
	../bootstrap/seeds/i386-linux/cupiddis.elf \
	../bootstrap/seeds/i386-linux/cupidld.elf \
	../bootstrap/seeds/i386-linux/cupidobj.elf \
	../bootstrap/seeds/i386-linux/cupidbuild.elf \
	../bootstrap/seeds/i386-windows/manifest.json \
	../bootstrap/seeds/i386-windows/cupidasm.exe \
	../bootstrap/seeds/i386-windows/cupidc.exe \
	../bootstrap/seeds/i386-windows/cupiddis.exe \
	../bootstrap/seeds/i386-windows/cupidld.exe \
	../bootstrap/seeds/i386-windows/cupidobj.exe \
	../bootstrap/seeds/i386-windows/cupidbuild.exe
TOOLCHAIN_MANIFEST_CONTRACT := \
	$(MAKE) -C .. -f bootstrap/host/Makefile publisher && \
	"../build/host-i386-$(if $(filter Windows_NT,$(OS)),windows,linux)/cupidbuild.$(TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX)" verify-sdk \
		--root "$(abspath ..)" --output "toolchain/$(CONTRACT_DIR)" \
		--seed-release bootstrap/seeds/release.json
CONTRACT_ARTIFACT := $(CONTRACT_DIR)/core-contract.elf
CUPIDC_PP_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidc-pp-contract.elf
CUPIDC_TYPE_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidc-type-contract.elf
CUPIDC_FRONTEND_CONTRACT_ARTIFACT := \
	$(CONTRACT_DIR)/cupidc-frontend-contract.elf
CUPIDC_IR_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidc-ir-contract.elf
CUPIDC_OBJECT_CONTRACT_ARTIFACT := \
	$(CONTRACT_DIR)/cupidc-object-contract.elf
ELF32_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/elf32-contract.elf
X86_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/x86-contract.elf
CUPIDDIS_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupiddis-contract.elf
CUPIDASM_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidasm-contract.elf
CUPIDASM_DEMOS_CONTRACT_ARTIFACT := \
	$(CONTRACT_DIR)/cupidasm-demos-contract.elf
CUPIDASM_KERNEL_ELF_CONTRACT_ARTIFACT := \
	$(CONTRACT_DIR)/cupidasm-kernel-elf-contract.elf
CUPIDOBJ_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidobj-contract.elf
CUPIDLD_CONTRACT_ARTIFACT := $(CONTRACT_DIR)/cupidld-contract.elf
USER_SYSCALL_ABI_CONTRACT_ARTIFACT := \
	$(CONTRACT_DIR)/user-syscall-abi-contract.elf
CONTRACT := $(CONTRACT_RUN) $(CONTRACT_ARTIFACT) --
CUPIDC_PP_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDC_PP_CONTRACT_ARTIFACT) --
CUPIDC_TYPE_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDC_TYPE_CONTRACT_ARTIFACT) --
CUPIDC_FRONTEND_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDC_FRONTEND_CONTRACT_ARTIFACT) --
CUPIDC_IR_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDC_IR_CONTRACT_ARTIFACT) --
CUPIDC_OBJECT_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDC_OBJECT_CONTRACT_ARTIFACT) --
CUPIDC_OBJECT_CONTRACT_SLOW := \
	$(CONTRACT_RUN) $(CUPIDC_OBJECT_CONTRACT_ARTIFACT) --timeout 1800 --
ELF32_CONTRACT := $(CONTRACT_RUN) $(ELF32_CONTRACT_ARTIFACT) --
X86_CONTRACT := $(CONTRACT_RUN) $(X86_CONTRACT_ARTIFACT) --
CUPIDDIS_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDDIS_CONTRACT_ARTIFACT) --
CUPIDASM_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDASM_CONTRACT_ARTIFACT) --
CUPIDASM_DEMOS_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDASM_DEMOS_CONTRACT_ARTIFACT) --
CUPIDASM_KERNEL_ELF_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDASM_KERNEL_ELF_CONTRACT_ARTIFACT) --
CUPIDOBJ_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDOBJ_CONTRACT_ARTIFACT) --
CUPIDLD_CONTRACT := \
	$(CONTRACT_RUN) $(CUPIDLD_CONTRACT_ARTIFACT) --
USER_SYSCALL_ABI_CONTRACT := \
	$(CONTRACT_RUN) $(USER_SYSCALL_ABI_CONTRACT_ARTIFACT) --
NATIVE_CONTRACT := $(BUILD_DIR)/core-contract$(EXE)
NATIVE_CUPIDC_PP_CONTRACT := $(BUILD_DIR)/cupidc-pp-contract$(EXE)
NATIVE_CUPIDC_TYPE_CONTRACT := \
	$(BUILD_DIR)/cupidc-type-contract$(EXE)
NATIVE_CUPIDC_FRONTEND_CONTRACT := \
	$(BUILD_DIR)/cupidc-frontend-contract$(EXE)
NATIVE_CUPIDC_IR_CONTRACT := $(BUILD_DIR)/cupidc-ir-contract$(EXE)
NATIVE_CUPIDC_OBJECT_CONTRACT := \
	$(BUILD_DIR)/cupidc-object-contract$(EXE)
NATIVE_CUPIDC_STACK_ENTRY_CONTRACT := \
	$(BUILD_DIR)/cupidc-stack-entry-contract$(EXE)
NATIVE_ELF32_CONTRACT := $(BUILD_DIR)/elf32-contract$(EXE)
NATIVE_X86_CONTRACT := $(BUILD_DIR)/x86-contract$(EXE)
NATIVE_CUPIDDIS_CONTRACT := $(BUILD_DIR)/cupiddis-contract$(EXE)
NATIVE_CUPIDDIS_KERNEL_ADAPTER_CONTRACT := \
	$(BUILD_DIR)/cupiddis-kernel-adapter-contract$(EXE)
NATIVE_CUPIDASM_CONTRACT := $(BUILD_DIR)/cupidasm-contract$(EXE)
NATIVE_CUPIDASM_DEMOS_CONTRACT := \
	$(BUILD_DIR)/cupidasm-demos-contract$(EXE)
NATIVE_CUPIDASM_KERNEL_ELF_CONTRACT := \
	$(BUILD_DIR)/cupidasm-kernel-elf-contract$(EXE)
NATIVE_CUPIDOBJ_CONTRACT := $(BUILD_DIR)/cupidobj-contract$(EXE)
NATIVE_CUPIDLD_CONTRACT := $(BUILD_DIR)/cupidld-contract$(EXE)
NATIVE_CUPIDBUILD_JPEG_CONTRACT := \
	$(BUILD_DIR)/cupidbuild-jpeg-contract$(EXE)
NATIVE_CUPIDBUILD_USER_ELF_CONTRACT := \
	$(BUILD_DIR)/cupidbuild-user-elf-contract$(EXE)
NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT := \
	$(BUILD_DIR)/cupidbuild-host-runner-contract$(EXE)
CUPIDC := $(BUILD_DIR)/cupidc$(EXE)
CUPIDC_PP_ACTIVE_CASES := tests/cupidc_pp_active_cases.inc
X86_CONTRACT_SUPPORT := tests/x86_active_cases.inc \
	tests/x86_catalogue_contract.inc tests/x86_inline_cases.inc \
	tests/x86_integer_contract.inc tests/x86_operand_contract.inc
CUPIDC_PP_GENERATED_SOURCES := ../kernel/cpu/ksyms_data.cc \
                              ../kernel/util/bin_programs_gen.cc \
                              ../kernel/util/demos_programs_gen.cc \
                              ../kernel/util/docs_programs_gen.cc
CUPIDC_HOSTED_I386_HEADERS := hosted/i386-linux/include/cupid_host_abi.h \
                              hosted/i386-linux/include/cupid_runtime.h \
                              hosted/i386-linux/include/direct.h \
                              hosted/i386-linux/include/errno.h \
                              hosted/i386-linux/include/stddef.h \
                              hosted/i386-linux/include/stdint.h \
                              hosted/i386-linux/include/stdio.h \
                               hosted/i386-linux/include/stdlib.h \
                               hosted/i386-linux/include/string.h \
                               hosted/i386-linux/include/unistd.h \
                               hosted/i386-linux/include/windows.h
CUPIDC_HOSTED_I386_RUNTIME := hosted/i386-linux/runtime.cc \
                              hosted/i386-linux/start.asm \
                              tests/hosted_i386_runtime_contract.cc
CUPIDC_HOSTED_I386_WINDOWS_RUNTIME := hosted/i386-windows/publication_runtime.cc \
                                      hosted/i386-windows/windows_utf8.cc \
                                      hosted/i386-windows/utf8_tool_start.asm \
                                      hosted/i386-windows/utf8_long_path_start.asm \
                                      hosted/i386-windows/final_path_start.asm \
                                      hosted/i386-windows/generation_clock.asm \
                                      hosted/i386-windows/observer_thread.asm \
                                      hosted/i386-windows/utf8_publication_start.asm \
                                      hosted/i386-windows/utf8_cupidbuild_start.asm \
                                      path_encoding.cc \
                                      hosted/i386-windows/publication_start.asm \
                                      hosted/i386-windows/cupidbuild_start.asm \
                                      hosted/i386-windows/runtime.cc \
                                      hosted/i386-windows/start.asm \
                                      hosted/i386-windows/tool_start.asm \
                                      tests/hosted_i386_windows_contract.cc \
                                      tests/hosted_i386_windows_runtime_contract.cc
CUPIDOBJ_FRAGMENTS := cupidobj_install_sources.inc cupidobj_iso.inc cupidobj_profile_manifest.inc
CUPIDBUILD_CORE_FRAGMENTS := cupidbuild_compile_inputs.inc cupidbuild_compile_profile.inc \
                             cupidbuild_disk_image.inc cupidbuild_kernel_image.inc \
                             cupidbuild_sdk_generation_windows.inc \
                             cupidbuild_validation.inc
CUPIDBUILD_HOST_FRAGMENTS := cupidbuild_host_candidate_store.inc \
                             cupidbuild_host_checked_process.inc \
                             cupidbuild_host_external_inputs.inc \
                             cupidbuild_host_frozen_inputs.inc \
                             cupidbuild_host_input_snapshots.inc \
                             cupidbuild_host_linux.inc \
                             cupidbuild_host_observer.inc \
                             cupidbuild_host_observer_binding.inc \
                             cupidbuild_host_observer_inventory.inc \
                             cupidbuild_host_observer_workers.inc \
                             cupidbuild_host_posix.inc \
                             cupidbuild_host_private_workspace.inc \
                             cupidbuild_host_profile_parent.inc \
                             cupidbuild_host_publication.inc \
                             cupidbuild_host_publication_lock.inc \
                             cupidbuild_host_source_paths.inc \
                             cupidbuild_host_transaction_lifetime.inc \
                             cupidbuild_host_windows.inc
CUPIDC_HOSTED_I386_CLOSURE := artifact_size_policy.cc artifact_size_policy.h contract_parse_internal.h \
                              path_encoding.h native_utf8.h \
                              contract_parse_internal.cc \
                              seed_manifest.cc seed_manifest.h \
                              seed_release.cc seed_release.h \
                              ctool.cc ctool.h ctool_host.cc ctool_host.h \
                              elf32.cc elf32.h pe32.h pe32_impl.h x86.cc x86.h x86_internal.h \
                              x86_decode.cc x86_encode.cc \
                              cupidbuild.cc cupidbuild.h cupidbuild_jpeg.h $(CUPIDBUILD_CORE_FRAGMENTS) \
                              cupidbuild_artifacts.cc cupidbuild_artifacts.h \
                              cupidbuild_user_abi.cc cupidbuild_user_abi.h \
                              user_syscall_abi.cc user_syscall_abi.h \
                              cupidbuild_host.cc cupidbuild_host.h $(CUPIDBUILD_HOST_FRAGMENTS) \
                              cupidbuild_source_path.cc cupidbuild_source_path.h \
                              cupidbuild_source_file.cc cupidbuild_source_file.h \
                              cupidbuild_source_stage.cc cupidbuild_source_stage.h \
                              cupidbuild_disk_integer.cc cupidbuild_disk_integer.h \
                              cupidbuild_disk_integer_tables.inc \
                              cupidbuild_disk_options.cc cupidbuild_disk_options.h \
                              cupidbuild_disk_input_discovery.cc cupidbuild_disk_input_discovery.h \
                              cupidbuild_iso.h cupidbuild_iso_capture.h \
                              cupidbuild_iso_image.h \
                              cupidbuild_iso_publication.h \
                              cupidbuild_iso.cc cupidbuild_iso_capture.cc \
                              cupidbuild_iso_image.cc cupidbuild_iso_publication.cc \
                              fat16_stage.cc fat16_stage.h fat16_names.cc fat16_names.h \
                              fat16_name_profiles.inc disk_image.cc disk_image.h \
                              cupidbuild_main.cc \
                              cupidc_pp.cc cupidc_pp.h cupidc_pp_internal.h \
                              cupidc_pp_lex.cc cupidc_pp_expand.cc cupidc_pp_condition.cc cupidc_pp_directives.cc \
                              cupidc_type.cc cupidc_type.h \
                              cupidc_frontend.cc cupidc_frontend.h cupidc_frontend_internal.h \
                              cupidc_frontend_addresses.cc cupidc_frontend_assembly_operands.cc cupidc_frontend_assembly_validation.cc cupidc_frontend_attributes.cc cupidc_frontend_bindings.cc cupidc_frontend_composite.cc cupidc_frontend_constant_expression.cc cupidc_frontend_conversions.cc cupidc_frontend_declarations.cc cupidc_frontend_declarators.cc cupidc_frontend_definitions.cc cupidc_frontend_floating_constants.cc cupidc_frontend_initializers.cc cupidc_frontend_layout_queries.cc cupidc_frontend_literals.cc cupidc_frontend_operators.cc cupidc_frontend_postfix.cc cupidc_frontend_publish.cc cupidc_frontend_statements.cc cupidc_frontend_static_values.cc cupidc_frontend_syntax_nodes.cc cupidc_frontend_types.cc \
                              cupidc_ir.cc cupidc_ir.h cupidc_ir_internal.h \
                              cupidc_ir_arithmetic.cc cupidc_ir_assembly.cc cupidc_ir_control.cc cupidc_ir_expressions.cc cupidc_ir_functions.cc cupidc_ir_initializers.cc cupidc_ir_stack.cc cupidc_ir_stores.cc cupidc_ir_types.cc \
                              cupidc_emit.cc cupidc_emit.h cupidc_emit_internal.h \
                              cupidc_emit_asm.cc cupidc_emit_asm_registers.cc cupidc_emit_asm_x87.cc cupidc_emit_calls.cc cupidc_emit_data.cc cupidc_emit_file_assembly.cc cupidc_emit_float.cc cupidc_emit_functions.cc cupidc_emit_instructions.cc cupidc_emit_types.cc cupidc_emit_wide.cc cupidc_emit_x86.cc cupidc_main.cc \
                              cupidasm.cc cupidasm.h cupidasm_internal.h \
                              cupidasm_elf.cc cupidasm_expr.cc cupidasm_layout.cc cupidasm_lex.cc cupidasm_parse.cc cupidasm_raw.cc cupidasm_main.cc \
                              cupiddis.cc cupiddis.h cupiddis_internal.h \
                              cupiddis_order.cc cupiddis_policy.cc cupiddis_raw.cc cupiddis_render_code.cc cupiddis_render_metadata.cc cupiddis_main.cc \
                              cupidld.cc cupidld.h cupidld_main.cc \
                              cupidobj.cc cupidobj.h cupidobj_main.cc $(CUPIDOBJ_FRAGMENTS) \
                              iso_fixture_bundle.cc iso_fixture_bundle.h \
                              $(CUPIDC_HOSTED_I386_HEADERS) \
                              $(CUPIDC_HOSTED_I386_RUNTIME)
CUPIDC_OBJECT_TEST_SOURCES := \
	tests/cupidc_object/aggregates.cc \
	tests/cupidc_object/attributes.cc \
	tests/cupidc_object/automatic.cc \
	tests/cupidc_object/bit_fields.cc \
	tests/cupidc_object/bridges.cc \
	tests/cupidc_object/control.cc \
	tests/cupidc_object/conversions.cc \
	tests/cupidc_object/declarations.cc \
	tests/cupidc_object/descriptors.cc \
	tests/cupidc_object/entry.cc \
	tests/cupidc_object/execution.cc \
	tests/cupidc_object/extended.cc \
	tests/cupidc_object/file_fabs.cc \
	tests/cupidc_object/file_math.cc \
	tests/cupidc_object/floating_math.cc \
	tests/cupidc_object/hosted.cc \
	tests/cupidc_object/inline_asm.cc \
	tests/cupidc_object/integer.cc \
	tests/cupidc_object/literals.cc \
	tests/cupidc_object/narrow.cc \
	tests/cupidc_object/pointers.cc \
	tests/cupidc_object/ports.cc \
	tests/cupidc_object/powers.cc \
	tests/cupidc_object/returns.cc \
	tests/cupidc_object/scalars.cc \
	tests/cupidc_object/simd.cc \
	tests/cupidc_object/static_checks.cc \
	tests/cupidc_object/static_data.cc \
	tests/cupidc_object/support.cc \
	tests/cupidc_object/transcendentals.cc \
	tests/cupidc_object/transport.cc \
	tests/cupidc_object/wide_calls.cc \
	tests/cupidc_object/wide_ops.cc \
	tests/cupidc_object/wide_values.cc
CUPIDC_OBJECT_TEST_HEADERS := $(wildcard tests/cupidc_object/*.h)
CUPIDC_OBJECT_TEST_OBJECTS := $(patsubst tests/cupidc_object/%.cc,$(BUILD_DIR)/cupidc_object_%.o,$(CUPIDC_OBJECT_TEST_SOURCES))
CUPIDC_CONTRACT_SOURCES := tests/core_contract.cc \
	tests/cupidc_pp_contract.cc tests/cupidc_type_contract.cc \
	tests/cupidc_frontend_contract.cc tests/cupidc_ir_contract.cc \
	tests/cupidc_object_contract.cc $(CUPIDC_OBJECT_TEST_SOURCES) tests/elf32_contract.cc \
	tests/x86_contract.cc tests/cupiddis_contract.cc \
	tests/cupiddis/images_contract.cc tests/cupiddis/raw_contract.cc \
	tests/cupidasm_contract.cc tests/cupidasm_demos_contract.cc \
	tests/cupidasm_kernel_elf_contract.cc tests/cupidobj_contract.cc \
	tests/cupidld_contract.cc tests/user_syscall_abi_contract.cc
USER_SYSCALL_ABI_INPUTS := ../tools/user_syscall_abi.py \
	../kernel/core/types.h ../kernel/core/syscall.h \
	../kernel/core/syscall.cc ../kernel/fs/vfs.h \
	../kernel/network/socket.h ../user/cupid.h
CUPIDC_CONTRACT_SUPPORT := $(wildcard tests/*.inc) \
	$(wildcard tests/*.h) tests/cupiddis/contract.h $(CUPIDC_OBJECT_TEST_HEADERS) ../kernel/lang/as_elf.cc \
	../kernel/lang/as_elf.h
TOOLCHAIN_MANIFEST_PUBLICATION_INPUTS := \
	$(CUPIDC_CONTRACT_SOURCES) $(CUPIDC_CONTRACT_SUPPORT) \
	$(CUPIDC_HOSTED_I386_HEADERS) \
	$(CUPIDC_HOSTED_I386_WINDOWS_RUNTIME) \
	$(USER_SYSCALL_ABI_INPUTS) \
	artifact_size_policy.h \
	path_encoding.h native_utf8.h \
	seed_manifest.h seed_release.h \
	ctool.h ctool_host.h cupidasm.h cupidbuild.h cupidbuild_host.h cupidbuild_jpeg.h \
	cupidbuild_source_path.h cupidbuild_source_file.h cupidbuild_source_stage.h \
	cupidbuild_disk_integer.h cupidbuild_disk_options.h cupidbuild_disk_input_discovery.h \
	cupidbuild_artifacts.h cupidbuild_user_abi.h user_syscall_abi.h \
	cupidbuild_iso.h cupidbuild_iso_capture.h cupidbuild_iso_image.h \
	cupidbuild_iso_publication.h \
	fat16_stage.h fat16_names.h disk_image.h \
	iso_fixture_bundle.h \
	cupidc_emit.h \
	cupidc_frontend.h cupidc_ir.h cupidc_pp.h cupidc_type.h \
	cupidc_emit_internal.h cupidc_frontend_internal.h cupidc_ir_internal.h cupidc_pp_internal.h \
	cupidasm_internal.h cupiddis_internal.h x86_internal.h \
	cupiddis.h cupidld.h cupidobj.h elf32.h pe32.h pe32_impl.h x86.h \
	x86.cc \
	contract_parse_internal.cc contract_parse_internal.h \
	hosted/sdk_stage_link.cc tests/hosted_i386_runtime_contract.cc \
	tests/toolchain_manifest_contract.cc \
	../tools/bootstrap_toolchain.py \
	../tools/cupidc_toolchain_contracts.py \
	../tools/__init__.py ../tools/bootstrap_user_abi.py \
	../tools/bootstrap_stage_release.py ../tools/seed_release_identity.py Makefile
TOOLCHAIN_MANIFEST_BOOTSTRAP_INPUTS := ../link.ld \
	$(filter-out tests/hosted_i386_runtime_contract.cc, \
		$(CUPIDC_HOSTED_I386_CLOSURE)) \
	$(CUPIDC_HOSTED_I386_WINDOWS_RUNTIME)
all: $(TOOLCHAIN_MANIFEST_PUBLICATION_INPUTS) \
	$(TOOLCHAIN_MANIFEST_BOOTSTRAP_INPUTS) \
	$(TOOLCHAIN_MANIFEST_PUBLICATION_SEED_INPUTS)
CUPIDC_CONTRACT_SEED := $(TOOLCHAIN_MANIFEST_PUBLICATION_SEED_INPUTS)
CUPIDC_HOSTED_I386_ARTIFACTS := $(CONTRACT_DIR)/cupidc-cupidasm.elf \
	$(CONTRACT_DIR)/cupidc-cupiddis.elf \
	$(CONTRACT_DIR)/cupidc-cupidld.elf \
	$(CONTRACT_DIR)/cupidc-cupidobj.elf \
	$(CONTRACT_DIR)/cupidc-cupidc.elf \
	$(CONTRACT_DIR)/cupidc-cupidbuild.elf \
	$(CONTRACT_DIR)/cupidc-runtime-contract.elf
CUPIDC_CONTRACT_ARTIFACTS := $(CONTRACT_ARTIFACT) \
	$(CUPIDC_PP_CONTRACT_ARTIFACT) $(CUPIDC_TYPE_CONTRACT_ARTIFACT) \
	$(CUPIDC_FRONTEND_CONTRACT_ARTIFACT) $(CUPIDC_IR_CONTRACT_ARTIFACT) \
	$(CUPIDC_OBJECT_CONTRACT_ARTIFACT) $(ELF32_CONTRACT_ARTIFACT) \
	$(X86_CONTRACT_ARTIFACT) $(CUPIDDIS_CONTRACT_ARTIFACT) \
	$(CUPIDASM_CONTRACT_ARTIFACT) $(CUPIDASM_DEMOS_CONTRACT_ARTIFACT) \
	$(CUPIDASM_KERNEL_ELF_CONTRACT_ARTIFACT) \
	$(CUPIDOBJ_CONTRACT_ARTIFACT) $(CUPIDLD_CONTRACT_ARTIFACT) \
	$(USER_SYSCALL_ABI_CONTRACT_ARTIFACT)
CUPIDDIS := $(BUILD_DIR)/cupiddis$(EXE)
CUPIDASM := $(BUILD_DIR)/cupidasm$(EXE)
CUPIDOBJ := $(BUILD_DIR)/cupidobj$(EXE)
CUPIDLD := $(BUILD_DIR)/cupidld$(EXE)
CUPIDBUILD := $(BUILD_DIR)/cupidbuild$(EXE)
X86_MODULE_OBJECTS := $(addprefix $(BUILD_DIR)/,x86.o x86_decode.o x86_encode.o)
CUPIDASM_MODULE_OBJECTS := $(addprefix $(BUILD_DIR)/,cupidasm.o cupidasm_elf.o cupidasm_expr.o cupidasm_layout.o cupidasm_lex.o cupidasm_parse.o cupidasm_raw.o)
CUPIDDIS_MODULE_OBJECTS := $(addprefix $(BUILD_DIR)/,cupiddis.o cupiddis_order.o cupiddis_policy.o cupiddis_raw.o cupiddis_render_code.o cupiddis_render_metadata.o)
CORE_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                $(BUILD_DIR)/core_contract.o
CUPIDC_EMIT_MODULES := cupidc_emit cupidc_emit_asm cupidc_emit_asm_registers cupidc_emit_asm_x87 cupidc_emit_calls cupidc_emit_data cupidc_emit_file_assembly cupidc_emit_float cupidc_emit_functions cupidc_emit_instructions cupidc_emit_types cupidc_emit_wide cupidc_emit_x86
CUPIDC_EMIT_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(CUPIDC_EMIT_MODULES)))
CUPIDC_FRONTEND_MODULES := cupidc_frontend cupidc_frontend_addresses cupidc_frontend_assembly_operands cupidc_frontend_assembly_validation cupidc_frontend_attributes cupidc_frontend_bindings cupidc_frontend_composite cupidc_frontend_constant_expression cupidc_frontend_conversions cupidc_frontend_declarations cupidc_frontend_declarators cupidc_frontend_definitions cupidc_frontend_floating_constants cupidc_frontend_initializers cupidc_frontend_layout_queries cupidc_frontend_literals cupidc_frontend_operators cupidc_frontend_postfix cupidc_frontend_publish cupidc_frontend_statements cupidc_frontend_static_values cupidc_frontend_syntax_nodes cupidc_frontend_types
CUPIDC_FRONTEND_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(CUPIDC_FRONTEND_MODULES)))
CUPIDC_PP_MODULES := cupidc_pp cupidc_pp_lex cupidc_pp_expand cupidc_pp_condition cupidc_pp_directives
CUPIDC_PP_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(CUPIDC_PP_MODULES)))
CUPIDC_PP_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                              $(BUILD_DIR)/ctool_host.o \
                              $(CUPIDC_PP_OBJECTS) \
                              $(BUILD_DIR)/cupidc_pp_contract.o
CUPIDC_TYPE_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                                $(BUILD_DIR)/ctool_host.o \
                                $(BUILD_DIR)/cupidc_type.o \
                                $(BUILD_DIR)/cupidc_type_contract.o
CUPIDC_FRONTEND_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                                    $(BUILD_DIR)/ctool_host.o \
                                    $(CUPIDC_PP_OBJECTS) \
                                    $(BUILD_DIR)/cupidc_type.o \
                                    $(CUPIDC_FRONTEND_OBJECTS) \
                                    $(BUILD_DIR)/cupidc_frontend_contract.o
CUPIDC_IR_MODULES := cupidc_ir cupidc_ir_assembly cupidc_ir_types cupidc_ir_stack cupidc_ir_expressions cupidc_ir_arithmetic cupidc_ir_stores cupidc_ir_initializers cupidc_ir_control cupidc_ir_functions
CUPIDC_IR_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(CUPIDC_IR_MODULES)))
CUPIDC_IR_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                              $(BUILD_DIR)/ctool_host.o \
                              $(CUPIDC_PP_OBJECTS) \
                              $(BUILD_DIR)/cupidc_type.o \
                              $(CUPIDC_FRONTEND_OBJECTS) \
                              $(CUPIDC_IR_OBJECTS) \
                              $(BUILD_DIR)/cupidc_ir_contract.o
CUPIDC_OBJECT_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                                  $(BUILD_DIR)/ctool_host.o \
                                  $(CUPIDASM_MODULE_OBJECTS) \
                                  $(CUPIDC_PP_OBJECTS) \
                                  $(BUILD_DIR)/cupidc_type.o \
                                  $(CUPIDC_FRONTEND_OBJECTS) \
                                  $(CUPIDC_IR_OBJECTS) \
                                  $(BUILD_DIR)/elf32.o \
                                  $(X86_MODULE_OBJECTS) \
                                  $(BUILD_DIR)/cupidld.o \
                                  $(CUPIDC_EMIT_OBJECTS) \
                                  $(BUILD_DIR)/cupidc_object_contract.o \
                                  $(CUPIDC_OBJECT_TEST_OBJECTS)
CUPIDC_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                  $(CUPIDC_PP_OBJECTS) $(BUILD_DIR)/cupidc_type.o \
                  $(CUPIDC_FRONTEND_OBJECTS) $(CUPIDC_IR_OBJECTS) \
                  $(CUPIDC_EMIT_OBJECTS) $(BUILD_DIR)/elf32.o \
                  $(X86_MODULE_OBJECTS) $(BUILD_DIR)/cupidc_main.o
CUPIDC_STACK_ENTRY_CONTRACT_OBJECTS := \
    $(filter-out $(CUPIDC_EMIT_OBJECTS) $(BUILD_DIR)/cupidc_main.o,$(CUPIDC_OBJECTS)) \
    $(filter-out $(BUILD_DIR)/cupidc_emit.o,$(CUPIDC_EMIT_OBJECTS)) \
    $(BUILD_DIR)/cupidc_emit_stack_entry.o $(BUILD_DIR)/cupidc_stack_transfer_entry_contract.o
ELF32_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                 $(BUILD_DIR)/elf32.o $(BUILD_DIR)/elf32_contract.o
X86_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
               $(X86_MODULE_OBJECTS) $(BUILD_DIR)/x86_contract.o
CUPIDDIS_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                            $(BUILD_DIR)/elf32.o \
                            $(X86_MODULE_OBJECTS) \
                            $(CUPIDDIS_MODULE_OBJECTS) \
                            $(BUILD_DIR)/cupiddis_contract.o \
                            $(BUILD_DIR)/cupiddis_images_contract.o $(BUILD_DIR)/cupiddis_raw_contract.o
CUPIDDIS_KERNEL_ADAPTER_CONTRACT_OBJECTS := \
	$(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
	$(BUILD_DIR)/elf32.o $(X86_MODULE_OBJECTS) $(CUPIDDIS_MODULE_OBJECTS) \
	$(BUILD_DIR)/cupiddis_kernel_adapter.o \
	$(BUILD_DIR)/cupiddis_kernel_adapter_contract.o
CUPIDDIS_KERNEL_ADAPTER_HOST_FLAGS := \
	-DCTOOL_KERNEL_ADAPTER_HOST_CONTRACT -DTYPES_H -DKERNEL_H \
	-include stdbool.h -include stdint.h
CUPIDDIS_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                    $(BUILD_DIR)/elf32.o \
                    $(X86_MODULE_OBJECTS) \
                    $(CUPIDDIS_MODULE_OBJECTS) $(BUILD_DIR)/cupiddis_main.o
CUPIDASM_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                            $(BUILD_DIR)/elf32.o $(X86_MODULE_OBJECTS) \
                            $(CUPIDASM_MODULE_OBJECTS) \
                            $(BUILD_DIR)/cupidasm_contract.o
CUPIDASM_DEMOS_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                                  $(BUILD_DIR)/ctool_host.o \
                                  $(BUILD_DIR)/elf32.o $(X86_MODULE_OBJECTS) \
                                  $(CUPIDASM_MODULE_OBJECTS) \
                                  $(BUILD_DIR)/cupidasm_demos_contract.o
CUPIDASM_KERNEL_ELF_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o \
                                       $(BUILD_DIR)/ctool_host.o \
                                       $(BUILD_DIR)/elf32.o $(X86_MODULE_OBJECTS) \
                                       $(CUPIDASM_MODULE_OBJECTS) \
                                       $(BUILD_DIR)/cupidld.o \
                                       $(BUILD_DIR)/as_elf.o \
                                       $(BUILD_DIR)/cupidasm_kernel_elf_contract.o
CUPIDASM_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                    $(BUILD_DIR)/elf32.o $(X86_MODULE_OBJECTS) \
                    $(CUPIDASM_MODULE_OBJECTS) $(BUILD_DIR)/cupidasm_main.o
CUPIDOBJ_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                            $(BUILD_DIR)/elf32.o $(BUILD_DIR)/cupidobj.o \
                            $(BUILD_DIR)/cupidobj_contract.o
CUPIDOBJ_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                    $(BUILD_DIR)/elf32.o $(BUILD_DIR)/cupidobj.o \
                    $(BUILD_DIR)/iso_fixture_bundle.o $(BUILD_DIR)/cupidobj_main.o
CUPIDLD_CONTRACT_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                           $(BUILD_DIR)/elf32.o $(BUILD_DIR)/cupidld.o \
                           $(BUILD_DIR)/cupidld_contract.o
CUPIDLD_OBJECTS := $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                   $(BUILD_DIR)/elf32.o $(BUILD_DIR)/cupidld.o \
                   $(BUILD_DIR)/cupidld_main.o
SEED_MANIFEST_OBJECTS := $(BUILD_DIR)/seed_manifest.o $(BUILD_DIR)/seed_release.o \
                         $(BUILD_DIR)/contract_parse_internal.o
CUPIDBUILD_SOURCE_OWNER_NAMES := cupidbuild_source_path cupidbuild_source_file cupidbuild_source_stage \
                                cupidbuild_disk_integer cupidbuild_disk_options cupidbuild_disk_input_discovery
CUPIDBUILD_SOURCE_OWNER_HEADERS := $(addsuffix .h,$(CUPIDBUILD_SOURCE_OWNER_NAMES))
CUPIDBUILD_SOURCE_OWNER_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix .o,$(CUPIDBUILD_SOURCE_OWNER_NAMES)))
CUPIDBUILD_DISK_OBJECTS := $(CUPIDBUILD_SOURCE_OWNER_OBJECTS) \
                          $(BUILD_DIR)/fat16_stage.o $(BUILD_DIR)/fat16_names.o $(BUILD_DIR)/disk_image.o
CUPIDBUILD_OBJECTS := $(CUPIDBUILD_DISK_OBJECTS) \
                      $(BUILD_DIR)/cupidbuild_artifacts.o $(BUILD_DIR)/artifact_size_policy.o \
                      $(BUILD_DIR)/cupidbuild_sdk_manifest.o \
                      $(BUILD_DIR)/user_syscall_abi.o $(BUILD_DIR)/cupidbuild_user_abi.o \
                      $(SEED_MANIFEST_OBJECTS) $(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o \
                      $(BUILD_DIR)/elf32.o $(BUILD_DIR)/cupidbuild_host.o \
                      $(BUILD_DIR)/cupidbuild.o \
                      $(BUILD_DIR)/iso_fixture_bundle.o $(BUILD_DIR)/cupidbuild_iso.o \
                      $(BUILD_DIR)/cupidbuild_iso_capture.o $(BUILD_DIR)/cupidbuild_iso_image.o \
                      $(BUILD_DIR)/cupidbuild_iso_publication.o \
                      $(BUILD_DIR)/cupidbuild_main.o
CUPIDBUILD_JPEG_CONTRACT_OBJECTS := $(SEED_MANIFEST_OBJECTS) \
	$(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o $(BUILD_DIR)/elf32.o \
	$(BUILD_DIR)/cupidbuild_host.o $(BUILD_DIR)/cupidbuild.o $(CUPIDBUILD_DISK_OBJECTS) \
	$(BUILD_DIR)/cupidbuild_jpeg_contract.o
CUPIDBUILD_USER_ELF_CONTRACT_OBJECTS := $(SEED_MANIFEST_OBJECTS) \
	$(BUILD_DIR)/ctool.o $(BUILD_DIR)/ctool_host.o $(BUILD_DIR)/elf32.o \
	$(BUILD_DIR)/cupidbuild_host.o $(BUILD_DIR)/cupidbuild.o $(CUPIDBUILD_DISK_OBJECTS) \
	$(BUILD_DIR)/cupidbuild_user_elf_contract.o
CUPIDBUILD_HOST_RUNNER_CONTRACT_FLAGS := \
	-DCUPIDBUILD_HOST_STREAM_LIMIT=4096
ifneq ($(OS),Windows_NT)
CUPIDBUILD_HOST_RUNNER_CONTRACT_FLAGS += \
	-DCUPIDBUILD_HOST_NATIVE_EINTR_TEST \
	-DCUPIDBUILD_HOST_CLOSE_FAILURE_TEST \
	-DCUPIDBUILD_HOST_LOW_FD_FAILURE_TEST \
	-DCUPIDBUILD_NOREPLACE_RACE_TEST
else
CUPIDBUILD_HOST_RUNNER_CONTRACT_FLAGS += \
	-DCUPIDBUILD_HOST_WINDOWS_TERMINATION_TEST
endif
CUPIDBUILD_HOST_RUNNER_CONTRACT_OBJECTS := \
	$(BUILD_DIR)/cupidbuild_host_runner_adapter.o \
	$(BUILD_DIR)/cupidbuild_host_runner_contract.o
ifeq ($(OS),Windows_NT)
NATIVE_UTF8_SUPPORT := $(BUILD_DIR)/path_encoding.o \
                      $(BUILD_DIR)/native_utf8.o $(BUILD_DIR)/native_utf8_entry.o
NATIVE_UTF8_ROLES := cupidc cupidasm cupiddis cupidobj cupidld cupidbuild
NATIVE_UTF8_MAIN_OBJECTS := $(addprefix $(BUILD_DIR)/,$(addsuffix _native_utf8_main.o,$(NATIVE_UTF8_ROLES)))
native_utf8_objects = $(filter-out $(BUILD_DIR)/ctool_host.o $(BUILD_DIR)/$(2)_main.o,$(1)) \
                     $(BUILD_DIR)/ctool_host_utf8.o $(BUILD_DIR)/$(2)_native_utf8_main.o \
                     $(NATIVE_UTF8_SUPPORT)
CUPIDC_OBJECTS := $(call native_utf8_objects,$(CUPIDC_OBJECTS),cupidc)
CUPIDASM_OBJECTS := $(call native_utf8_objects,$(CUPIDASM_OBJECTS),cupidasm)
CUPIDDIS_OBJECTS := $(call native_utf8_objects,$(CUPIDDIS_OBJECTS),cupiddis)
CUPIDOBJ_OBJECTS := $(call native_utf8_objects,$(CUPIDOBJ_OBJECTS),cupidobj)
CUPIDLD_OBJECTS := $(call native_utf8_objects,$(CUPIDLD_OBJECTS),cupidld)
CUPIDBUILD_OBJECTS := $(call native_utf8_objects,$(CUPIDBUILD_OBJECTS),cupidbuild)
CUPIDBUILD_OBJECTS := $(filter-out $(BUILD_DIR)/cupidbuild_host.o,$(CUPIDBUILD_OBJECTS)) \
                      $(BUILD_DIR)/cupidbuild_host_utf8.o
CUPIDBUILD_HOST_RUNNER_CONTRACT_OBJECTS += $(BUILD_DIR)/path_encoding.o
else
CUPIDBUILD_OBJECTS += $(BUILD_DIR)/path_encoding.o
endif
CUPIDBUILD_JPEG_CONTRACT_OBJECTS += $(BUILD_DIR)/path_encoding.o
CUPIDBUILD_USER_ELF_CONTRACT_OBJECTS += $(BUILD_DIR)/path_encoding.o
NATIVE_ORACLE_ARTIFACTS := $(NATIVE_CONTRACT) \
	$(NATIVE_CUPIDC_PP_CONTRACT) $(NATIVE_CUPIDC_TYPE_CONTRACT) \
	$(NATIVE_CUPIDC_FRONTEND_CONTRACT) $(NATIVE_CUPIDC_IR_CONTRACT) \
	$(NATIVE_CUPIDC_OBJECT_CONTRACT) $(CUPIDC) \
	$(NATIVE_ELF32_CONTRACT) $(NATIVE_X86_CONTRACT) \
	$(NATIVE_CUPIDDIS_CONTRACT) \
	$(NATIVE_CUPIDDIS_KERNEL_ADAPTER_CONTRACT) $(CUPIDDIS) \
	$(NATIVE_CUPIDASM_CONTRACT) $(NATIVE_CUPIDASM_DEMOS_CONTRACT) \
	$(NATIVE_CUPIDASM_KERNEL_ELF_CONTRACT) $(CUPIDASM) \
	$(NATIVE_CUPIDOBJ_CONTRACT) $(CUPIDOBJ) \
	$(NATIVE_CUPIDLD_CONTRACT) $(CUPIDLD) $(CUPIDBUILD)
BOOTSTRAP_ARTIFACTS := $(CUPIDC_CONTRACT_ARTIFACTS) \
	$(CUPIDC_HOSTED_I386_ARTIFACTS)
CFLAGS ?= -std=c11 -O2 -pedantic -Werror -Wall -Wextra -Wshadow \
          -Wpointer-arith -Wcast-qual -Wstrict-prototypes \
          -Wmissing-prototypes -Wconversion -Wsign-conversion
CPPFLAGS ?=
override CPPFLAGS += -I.
ifneq ($(checkout),)
ifeq ($(MAKECMDGOALS),native-tools)
# The comparison tools build directly in the checkout, outside entry.mk.
CUPID_JOBS ?= 8
ifeq ($(filter -j% --jobserver%,$(MAKEFLAGS)),)
MAKEFLAGS += -j$(or $(CUPID_JOBS),8)
endif
endif
native-dirs := shared shared/x86 $(native-names) \
               cupidc/preprocessor cupidc/frontend cupidc/ir cupidc/emitter \
               cupidasm/frontend cupidasm/output cupiddis/inspection cupiddis/report \
               cupidbuild/host cupidbuild/disk cupidbuild/source cupidbuild/iso
vpath %.cc $(native-dirs)
vpath %.inc $(native-dirs)
vpath %.h $(native-dirs)
override CPPFLAGS += $(addprefix -I,$(native-dirs))
native-headers := $(wildcard $(addsuffix /*.h,$(native-dirs)))
else
native-headers := $(wildcard *.h)
endif

.PHONY: native-tools
native-tools: $(CUPIDC) $(CUPIDASM) $(CUPIDDIS) $(CUPIDLD) $(CUPIDOBJ) $(CUPIDBUILD)
ifeq ($(OS),Windows_NT)
# These modules bound their standard strcpy destinations before copying.
# Microsoft's CRT deprecation is specific to the native oracle headers.
$(BUILD_DIR)/cupidbuild_host.o $(BUILD_DIR)/cupidbuild_disk_options.o \
$(BUILD_DIR)/cupidbuild_sdk_manifest.o: override CPPFLAGS += -D_CRT_SECURE_NO_WARNINGS
endif
LDFLAGS ?=

.DEFAULT_GOAL := all

all: $(CONTRACT_MANIFEST) $(BOOTSTRAP_ARTIFACTS) \
     $(TOOLCHAIN_MANIFEST_EXECUTION_INPUTS) ../bootstrap/seeds/release.json Makefile
	$(TOOLCHAIN_MANIFEST_CONTRACT)

$(BUILD_DIR):
ifeq ($(OS),Windows_NT)
	if not exist "$(subst /,\,$@)\." mkdir "$(subst /,\,$@)"
else
	mkdir -p "$@"
endif

$(BUILD_DIR)/ctool.o: ctool.cc ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/ctool_host.o: ctool_host.cc ctool_host.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/path_encoding.o: path_encoding.cc path_encoding.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

ifeq ($(OS),Windows_NT)
$(BUILD_DIR)/native_utf8.o: hosted/native-windows/native_utf8.cc native_utf8.h path_encoding.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/native_utf8_entry.o: hosted/native-windows/native_utf8_entry.cc native_utf8.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/ctool_host_utf8.o: ctool_host.cc native_utf8.h ctool_host.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCUPID_NATIVE_UTF8_ENABLE -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_host_utf8.o: cupidbuild_host.cc native_utf8.h path_encoding.h cupidbuild_host.h $(CUPIDBUILD_HOST_FRAGMENTS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_CRT_SECURE_NO_WARNINGS -DCUPID_NATIVE_UTF8_ENABLE -x c -c $< -o $@

$(NATIVE_UTF8_MAIN_OBJECTS): $(BUILD_DIR)/%_native_utf8_main.o: %_main.cc $(native-headers) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCUPID_NATIVE_UTF8_ENABLE -Dmain=cupid_tool_utf8_main -x c -c $< -o $@
endif

$(CUPIDC_PP_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupidc_pp_internal.h cupidc_pp.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_type.o: cupidc_type.cc cupidc_type.h cupidc_pp.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDC_FRONTEND_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupidc_frontend_internal.h cupidc_frontend.h \
                                cupidc_type.h cupidc_pp.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDC_IR_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupidc_ir_internal.h cupidc_ir.h cupidc_frontend.h \
                          cupidc_type.h cupidc_pp.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDC_EMIT_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupidc_emit_internal.h cupidc_emit.h cupidc_frontend.h \
                            cupidc_ir.h cupidc_type.h cupidc_pp.h elf32.h \
                            x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_main.o: cupidc_main.cc cupidc_emit.h cupidc_ir.h \
                            cupidc_frontend.h cupidc_type.h cupidc_pp.h \
                            ctool_host.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/elf32.o: elf32.cc elf32.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(X86_MODULE_OBJECTS): $(BUILD_DIR)/%.o: %.cc x86_internal.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDDIS_MODULE_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupiddis_internal.h cupiddis.h pe32_impl.h elf32.h pe32.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupiddis_main.o: cupiddis_main.cc cupiddis.h ctool_host.h ctool.h elf32.h pe32.h x86.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDASM_MODULE_OBJECTS): $(BUILD_DIR)/%.o: %.cc cupidasm_internal.h cupidasm.h elf32.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidasm_main.o: cupidasm_main.cc cupidasm.h ctool_host.h ctool.h elf32.h x86.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidobj.o: cupidobj.cc cupidobj.h elf32.h ctool.h $(CUPIDOBJ_FRAGMENTS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/iso_fixture_bundle.o: iso_fixture_bundle.cc iso_fixture_bundle.h cupidobj.h ctool.h elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidobj_main.o: cupidobj_main.cc cupidobj.h iso_fixture_bundle.h ctool_host.h ctool.h elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidld.o: cupidld.cc cupidld.h elf32.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidld_main.o: cupidld_main.cc cupidld.h ctool_host.h ctool.h elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_host.o: cupidbuild_host.cc cupidbuild_host.h path_encoding.h $(CUPIDBUILD_HOST_FRAGMENTS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDBUILD_SOURCE_OWNER_OBJECTS): $(BUILD_DIR)/%.o: %.cc $(CUPIDBUILD_SOURCE_OWNER_HEADERS) cupidbuild_disk_integer_tables.inc cupidbuild_host.h fat16_names.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_host_runner_adapter.o: \
    cupidbuild_host.cc cupidbuild_host.h path_encoding.h $(CUPIDBUILD_HOST_FRAGMENTS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CUPIDBUILD_HOST_RUNNER_CONTRACT_FLAGS) \
		-x c -c $< -o $@

$(BUILD_DIR)/contract_parse_internal.o: contract_parse_internal.cc contract_parse_internal.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/seed_release.o: seed_release.cc seed_release.h contract_parse_internal.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/seed_manifest.o: private override CPPFLAGS += -DCUPIDBUILD_SDK_SEED_PROFILE=1
$(BUILD_DIR)/seed_manifest.o: seed_manifest.cc seed_manifest.h seed_release.h \
    contract_parse_internal.h cupidbuild_host.h ctool.h elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild.o: cupidbuild.cc cupidbuild.h cupidbuild_host.h cupidbuild_jpeg.h seed_manifest.h \
                          $(CUPIDBUILD_CORE_FRAGMENTS) $(CUPIDBUILD_SOURCE_OWNER_HEADERS) \
                          disk_image.h fat16_names.h fat16_stage.h \
                          contract_parse_internal.h ctool.h ctool_host.h elf32.h pe32.h pe32_impl.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_artifacts.o: cupidbuild_artifacts.cc cupidbuild_artifacts.h \
    artifact_size_policy.h cupidbuild.h cupidbuild_host.h seed_manifest.h seed_release.h \
    ctool.h elf32.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/artifact_size_policy.o: artifact_size_policy.cc artifact_size_policy.h contract_parse_internal.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/user_syscall_abi.o: user_syscall_abi.cc user_syscall_abi.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_user_abi.o: cupidbuild_user_abi.cc cupidbuild_user_abi.h \
    user_syscall_abi.h cupidbuild_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_sdk_manifest.o: tests/toolchain_manifest_contract.cc contract_parse_internal.h \
    cupidbuild.h cupidbuild_host.h seed_manifest.h seed_release.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -DCUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY \
		-DCUPID_TOOLCHAIN_MANIFEST_LIVE -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_main.o $(BUILD_DIR)/cupidbuild_native_utf8_main.o: private override CPPFLAGS += -DCUPID_TOOLCHAIN_MANIFEST_LIVE

$(BUILD_DIR)/cupidbuild_main.o: cupidbuild_main.cc cupidbuild.h cupidbuild_artifacts.h \
    artifact_size_policy.h contract_parse_internal.h cupidbuild_user_abi.h user_syscall_abi.h \
    cupidbuild_iso_publication.h cupidbuild_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_iso.o: cupidbuild_iso.cc cupidbuild_iso.h cupidobj.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_iso_capture.o: cupidbuild_iso_capture.cc cupidbuild_iso_capture.h \
    cupidbuild_iso.h cupidbuild_host.h cupidobj.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_iso_image.o: cupidbuild_iso_image.cc cupidbuild_iso_image.h \
    cupidbuild_iso.h cupidobj.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_iso_publication.o: cupidbuild_iso_publication.cc cupidbuild_iso_publication.h \
    cupidbuild_iso_capture.h cupidbuild_iso_image.h cupidbuild_iso.h cupidobj.h ctool.h \
    cupidbuild.h cupidbuild_host.h iso_fixture_bundle.h seed_manifest.h elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/fat16_stage.o: fat16_stage.cc fat16_stage.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/fat16_names.o: fat16_names.cc fat16_names.h fat16_name_profiles.inc | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/disk_image.o: disk_image.cc disk_image.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

# Native contracts read the checkout. SDK builds use the staged names.
kernel-dir := $(if $(checkout),../src/kernel,../kernel)
assembly-dir := $(kernel-dir)/lang$(if $(checkout),/assembly)
vfs-dir := $(kernel-dir)/fs$(if $(checkout),/vfs)
ifneq ($(checkout),)
adapter-includes := $(addprefix -I,$(assembly-dir) $(kernel-dir)/lang $(kernel-dir)/core $(kernel-dir)/cpu $(vfs-dir))
else
adapter-includes := -I../kernel/lang -I../kernel/core -I../kernel/cpu -I../kernel/fs
endif

$(BUILD_DIR)/as_elf.o: $(assembly-dir)/as_elf.cc $(assembly-dir)/as_elf.h cupidasm.h cupidld.h ctool.h elf32.h x86.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -I$(assembly-dir) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/core_contract.o: tests/core_contract.cc ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_pp_contract.o: tests/cupidc_pp_contract.cc \
                                 tests/cupidc_pp_conditional_cases.inc \
                                 tests/cupidc_pp_source_contract.inc \
                                 tests/cupidc_pp_directive_contract.inc \
                                 tests/cupidc_pp_macro_contract.inc \
                                 tests/cupidc_pp_include_contract.inc \
                                 $(CUPIDC_PP_ACTIVE_CASES) \
                                 cupidc_pp.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_type_contract.o: tests/cupidc_type_contract.cc \
                                   tests/cupidc_layout_stress_contract.inc \
                                   cupidc_type.h cupidc_pp.h \
                                   ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_frontend_contract.o: \
    tests/cupidc_frontend_contract.cc $(CUPIDC_PP_ACTIVE_CASES) \
    tests/cupidc_static_long_double_arithmetic_fixture.h \
    tests/cupidc_static_long_double_control_fixture.h \
    tests/cupidc_static_long_double_integer_fixture.h \
    cupidc_frontend.h cupidc_type.h cupidc_pp.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_ir_contract.o: tests/cupidc_ir_contract.cc \
    tests/cupidc_source_spelling_fixture.h \
    tests/cupidc_static_long_double_arithmetic_fixture.h \
    tests/cupidc_static_long_double_control_fixture.h \
    tests/cupidc_static_long_double_integer_fixture.h \
    cupidc_ir.h cupidc_frontend.h cupidc_type.h cupidc_pp.h \
    ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

CUPIDC_OBJECT_TEST_DEPS := $(CUPIDC_OBJECT_TEST_HEADERS) cupidc_emit.h cupidc_ir.h \
    cupidc_frontend.h cupidc_type.h cupidc_pp.h cupidasm.h cupidld.h elf32.h x86.h \
    ctool.h ctool_host.h $(CUPIDC_HOSTED_I386_HEADERS)
$(BUILD_DIR)/cupidc_object_contract.o: tests/cupidc_object_contract.cc $(CUPIDC_OBJECT_TEST_DEPS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(CUPIDC_OBJECT_TEST_OBJECTS): $(BUILD_DIR)/cupidc_object_%.o: tests/cupidc_object/%.cc $(CUPIDC_OBJECT_TEST_DEPS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_object_support.o: tests/cupidc_source_spelling_fixture.h
$(BUILD_DIR)/cupidc_object_scalars.o: tests/cupidc_exact_floating_literal_fixture.h
$(BUILD_DIR)/cupidc_object_conversions.o: tests/cupidc_static_long_double_arithmetic_fixture.h
$(BUILD_DIR)/cupidc_object_extended.o $(BUILD_DIR)/cupidc_object_transport.o: \
    tests/cupidc_static_long_double_control_fixture.h tests/cupidc_static_long_double_integer_fixture.h

$(BUILD_DIR)/elf32_contract.o: tests/elf32_contract.cc elf32.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidc_emit_stack_entry.o: cupidc_emit.cc cupidc_emit_internal.h \
    cupidc_emit.h cupidc_ir.h cupidc_frontend.h elf32.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Dctool_c_lower_ir=stack_test_lower_ir -x c -c $< -o $@

$(BUILD_DIR)/cupidc_stack_transfer_entry_contract.o: \
    tests/cupidc/runtime/cupidc_stack_transfer_entry_contract.cc cupidc_emit.h \
    cupidc_ir.h cupidc_frontend.h cupidc_type.h cupidc_pp.h \
    elf32.h x86.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/x86_contract.o: tests/x86_contract.cc \
    $(X86_CONTRACT_SUPPORT) x86.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

CUPIDDIS_TEST_HEADERS := tests/cupiddis/contract.h cupiddis.h x86.h ctool.h ctool_host.h
$(BUILD_DIR)/cupiddis_contract.o: tests/cupiddis_contract.cc $(CUPIDDIS_TEST_HEADERS) elf32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupiddis_images_contract.o: tests/cupiddis/images_contract.cc $(CUPIDDIS_TEST_HEADERS) elf32.h pe32.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupiddis_raw_contract.o: tests/cupiddis/raw_contract.cc $(CUPIDDIS_TEST_HEADERS) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupiddis_kernel_adapter.o: $(assembly-dir)/dis.cc \
    $(assembly-dir)/dis.h $(kernel-dir)/lang/ctool_kernel.h \
    $(kernel-dir)/core/kernel.h $(kernel-dir)/core/types.h $(kernel-dir)/cpu/isr.h \
    $(vfs-dir)/vfs.h cupiddis.h elf32.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CUPIDDIS_KERNEL_ADAPTER_HOST_FLAGS) \
		$(adapter-includes) \
		$(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupiddis_kernel_adapter_contract.o: \
    tests/cupiddis/cupiddis_kernel_adapter_contract.cc $(assembly-dir)/dis.h \
    $(kernel-dir)/lang/ctool_kernel.h $(kernel-dir)/core/kernel.h $(kernel-dir)/core/types.h \
    ctool_host.h cupiddis.h elf32.h x86.h ctool.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CUPIDDIS_KERNEL_ADAPTER_HOST_FLAGS) \
		$(adapter-includes) \
		$(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidasm_contract.o: tests/cupidasm_contract.cc tests/cupidasm_source_contract.inc \
                                cupidasm.h elf32.h x86.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidasm_demos_contract.o: tests/cupidasm_demos_contract.cc cupidasm.h elf32.h x86.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidasm_kernel_elf_contract.o: tests/cupidasm_kernel_elf_contract.cc \
    tests/cupidasm_publication_contract.inc $(assembly-dir)/as_elf.h \
    cupidasm.h cupidld.h x86.h elf32.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -I$(assembly-dir) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidobj_contract.o: tests/cupidobj_contract.cc tests/cupidobj_image_contract.inc \
                               cupidobj.h elf32.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidld_contract.o: tests/cupidld_contract.cc tests/cupidld_pe32_cases.inc \
                                cupidld.h elf32.h ctool.h ctool_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_jpeg_contract.o: \
    tests/cupidbuild/artifacts/cupidbuild_jpeg_contract.cc cupidbuild.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_user_elf_contract.o: \
    tests/cupidbuild/artifacts/cupidbuild_user_elf_contract.cc cupidbuild.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -x c -c $< -o $@

$(BUILD_DIR)/cupidbuild_host_runner_contract.o: \
    tests/cupidbuild/host/cupidbuild_host_runner_contract.cc cupidbuild_host.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CUPIDBUILD_HOST_RUNNER_CONTRACT_FLAGS) \
		-x c -c $< -o $@

$(NATIVE_CONTRACT): $(CORE_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CORE_OBJECTS) -o $@

$(NATIVE_CUPIDC_PP_CONTRACT): $(CUPIDC_PP_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_PP_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDC_TYPE_CONTRACT): $(CUPIDC_TYPE_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_TYPE_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDC_FRONTEND_CONTRACT): $(CUPIDC_FRONTEND_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_FRONTEND_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDC_IR_CONTRACT): $(CUPIDC_IR_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_IR_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDC_OBJECT_CONTRACT): $(CUPIDC_OBJECT_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_OBJECT_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDC_STACK_ENTRY_CONTRACT): $(CUPIDC_STACK_ENTRY_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_STACK_ENTRY_CONTRACT_OBJECTS) -o $@

$(CUPIDC): $(CUPIDC_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDC_OBJECTS) -o $@

$(CONTRACT_MANIFEST): $(TOOLCHAIN_MANIFEST_PUBLICATION_INPUTS) \
	$(TOOLCHAIN_MANIFEST_BOOTSTRAP_INPUTS) \
	$(TOOLCHAIN_MANIFEST_PUBLICATION_SEED_INPUTS) \
	../bootstrap/seeds/release.json $(SDK_DRIVER)
	$(SDK_MAKE) -C .. -f bootstrap/host/Makefile sdk TARGET_OS=linux OUTPUT="toolchain/$(CONTRACT_DIR)"

$(CUPIDC_CONTRACT_ARTIFACTS) $(CUPIDC_HOSTED_I386_ARTIFACTS): \
	$(CONTRACT_MANIFEST)

$(NATIVE_ELF32_CONTRACT): $(ELF32_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(ELF32_OBJECTS) -o $@

$(NATIVE_X86_CONTRACT): $(X86_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(X86_OBJECTS) -o $@

$(NATIVE_CUPIDDIS_CONTRACT): $(CUPIDDIS_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDDIS_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDDIS_KERNEL_ADAPTER_CONTRACT): \
    $(CUPIDDIS_KERNEL_ADAPTER_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) \
		$(CUPIDDIS_KERNEL_ADAPTER_CONTRACT_OBJECTS) -o $@

$(CUPIDDIS): $(CUPIDDIS_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDDIS_OBJECTS) -o $@

$(NATIVE_CUPIDASM_CONTRACT): $(CUPIDASM_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDASM_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDASM_DEMOS_CONTRACT): $(CUPIDASM_DEMOS_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDASM_DEMOS_CONTRACT_OBJECTS) -o $@

$(NATIVE_CUPIDASM_KERNEL_ELF_CONTRACT): $(CUPIDASM_KERNEL_ELF_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDASM_KERNEL_ELF_CONTRACT_OBJECTS) -o $@

$(CUPIDASM): $(CUPIDASM_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDASM_OBJECTS) -o $@

$(NATIVE_CUPIDOBJ_CONTRACT): $(CUPIDOBJ_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDOBJ_CONTRACT_OBJECTS) -o $@

$(CUPIDOBJ): $(CUPIDOBJ_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDOBJ_OBJECTS) -o $@

$(NATIVE_CUPIDLD_CONTRACT): $(CUPIDLD_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDLD_CONTRACT_OBJECTS) -o $@

$(CUPIDLD): $(CUPIDLD_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDLD_OBJECTS) -o $@

$(CUPIDBUILD): $(CUPIDBUILD_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) $(CUPIDBUILD_OBJECTS) \
		$(CUPIDBUILD_HOST_LIBS) -o $@

$(NATIVE_CUPIDBUILD_JPEG_CONTRACT): $(CUPIDBUILD_JPEG_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) \
		$(CUPIDBUILD_JPEG_CONTRACT_OBJECTS) $(CUPIDBUILD_HOST_LIBS) -o $@

$(NATIVE_CUPIDBUILD_USER_ELF_CONTRACT): $(CUPIDBUILD_USER_ELF_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) \
		$(CUPIDBUILD_USER_ELF_CONTRACT_OBJECTS) $(CUPIDBUILD_HOST_LIBS) -o $@

$(NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT): \
    $(CUPIDBUILD_HOST_RUNNER_CONTRACT_OBJECTS)
	$(CC) $(CFLAGS) $(LDFLAGS) $(HOST_REPRO_LDFLAGS) \
		$(CUPIDBUILD_HOST_RUNNER_CONTRACT_OBJECTS) \
		$(CUPIDBUILD_HOST_LIBS) -o $@

# The SDK verifier needs a quiet tree. Once it succeeds, each contract
# runner uses a private directory. Keep self-host link outputs in one
# group and run the native integration tests after all groups finish.
override CONTRACT_TESTS := test-self-host test-preprocessor test-frontend test-ir \
                  test-objects test-machine test-assembler test-linker
.PHONY: check-test-sdk $(CONTRACT_TESTS)
test: $(CONTRACT_TESTS)
	$(NATIVE_CUPIDBUILD_JPEG_CONTRACT)
	$(NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT) all

check-test-sdk: $(CONTRACT_MANIFEST) \
      $(X86_CONTRACT_SUPPORT) \
      $(CUPIDC_PP_ACTIVE_CASES) $(CUPIDC_HOSTED_I386_RUNTIME) \
      $(NATIVE_CUPIDBUILD_JPEG_CONTRACT) \
      $(NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT)
	$(TOOLCHAIN_MANIFEST_CONTRACT)

test-preprocessor: check-test-sdk
	$(CONTRACT) foundations
	$(CONTRACT) paths
	$(CONTRACT) diagnostics
	$(CONTRACT) limits
	$(USER_SYSCALL_ABI_CONTRACT) check ..
	$(CUPIDC_PP_CONTRACT) phases
	$(CUPIDC_PP_CONTRACT) tokens
	$(CUPIDC_PP_CONTRACT) errors
	$(CUPIDC_PP_CONTRACT) unsupported
	$(CUPIDC_PP_CONTRACT) line-directives
	$(CUPIDC_PP_CONTRACT) line-files
	$(CUPIDC_PP_CONTRACT) line-errors
	$(CUPIDC_PP_CONTRACT) line-scale
	$(CUPIDC_PP_CONTRACT) conditional-expressions
	$(CUPIDC_PP_CONTRACT) predefined
	$(CUPIDC_PP_CONTRACT) predefined-files
	$(CUPIDC_PP_CONTRACT) predefined-errors
	$(CUPIDC_PP_CONTRACT) pragmas
	$(CUPIDC_PP_CONTRACT) pragma-files
	$(CUPIDC_PP_CONTRACT) pragma-errors
	$(CUPIDC_PP_CONTRACT) pragma-scale
	$(CUPIDC_PP_CONTRACT) cupid-exe
	$(CUPIDC_PP_CONTRACT) cupid-exe-active ..
	$(CUPIDC_PP_CONTRACT) cupid-exe-files
	$(CUPIDC_PP_CONTRACT) cupid-exe-errors
	$(CUPIDC_PP_CONTRACT) cupid-exe-scale
	$(CUPIDC_PP_CONTRACT) conditional-errors
	$(CUPIDC_PP_CONTRACT) conditional-active
	$(CUPIDC_PP_CONTRACT) conditional-scale
	$(CUPIDC_PP_CONTRACT) function-macros
	$(CUPIDC_PP_CONTRACT) function-scale
	$(CUPIDC_PP_CONTRACT) macro-operators
	$(CUPIDC_PP_CONTRACT) macro-gnu
	$(CUPIDC_PP_CONTRACT) macro-operator-scale
	$(CUPIDC_PP_CONTRACT) macro-active-cases .
	$(CUPIDC_PP_CONTRACT) macro-operator-errors
	$(CUPIDC_PP_CONTRACT) function-errors
	$(CUPIDC_PP_CONTRACT) object-includes
	$(CUPIDC_PP_CONTRACT) include-macros
	$(CUPIDC_PP_CONTRACT) include-macro-errors
	$(CUPIDC_PP_CONTRACT) include-macro-scale
	$(CUPIDC_PP_CONTRACT) active-corpus ..
	$(CUPIDC_PP_CONTRACT) directive-errors
	$(CUPIDC_PP_CONTRACT) limits
	$(CUPIDC_TYPE_CONTRACT) scalars
	$(CUPIDC_TYPE_CONTRACT) fat16
	$(CUPIDC_TYPE_CONTRACT) records
	$(CUPIDC_TYPE_CONTRACT) errors
	$(CUPIDC_TYPE_CONTRACT) scale
	$(CUPIDC_TYPE_CONTRACT) adversarial

test-frontend: check-test-sdk ../src/kernel/cpu/simd_intrin.h
	$(CUPIDC_FRONTEND_CONTRACT) cupid-types ..
	$(CUPIDC_FRONTEND_CONTRACT) fat16 ..
	$(CUPIDC_FRONTEND_CONTRACT) redeclarations ..
	$(CUPIDC_FRONTEND_CONTRACT) attributes ..
	$(CUPIDC_FRONTEND_CONTRACT) section-attributes ..
	$(CUPIDC_FRONTEND_CONTRACT) unused-attributes ..
	$(CUPIDC_FRONTEND_CONTRACT) used-attributes ..
	$(CUPIDC_FRONTEND_CONTRACT) static-asserts ..
	$(CUPIDC_FRONTEND_CONTRACT) function-bodies ..
	$(CUPIDC_FRONTEND_CONTRACT) old-style-empty-functions ..
	$(CUPIDC_FRONTEND_CONTRACT) variadic-callees ..
	$(CUPIDC_FRONTEND_CONTRACT) wide-variadics ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-transport ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-arithmetic ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-comparisons ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-conversions ..
	$(CUPIDC_FRONTEND_CONTRACT) wide-integer-floating ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-truth ..
	$(CUPIDC_FRONTEND_CONTRACT) floating-scalars ..
	$(CUPIDC_FRONTEND_CONTRACT) static-long-double-arithmetic ..
	$(CUPIDC_FRONTEND_CONTRACT) inline-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) port-io-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) privileged-register-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) fxsave-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) legacy-port-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) state-memory-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) atomic-builtins ..
	$(CUPIDC_FRONTEND_CONTRACT) pointer-output-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) call-next-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) operand-free-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) kernel-start-assembly ..
	$(CUPIDC_FRONTEND_CONTRACT) block-bindings ..
	$(CUPIDC_FRONTEND_CONTRACT) block-typedefs ..
	$(CUPIDC_FRONTEND_CONTRACT) block-externs ..
	$(CUPIDC_FRONTEND_CONTRACT) block-functions ..
	$(CUPIDC_FRONTEND_CONTRACT) block-enums ..
	$(CUPIDC_FRONTEND_CONTRACT) scalar-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) static-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) aggregate-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) automatic-aggregate-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) designated-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) file-scope-initializers ..
	$(CUPIDC_FRONTEND_CONTRACT) scalar-returns ..
	$(CUPIDC_FRONTEND_CONTRACT) conditional-expressions ..
	$(CUPIDC_FRONTEND_CONTRACT) aggregate-values ..
	$(CUPIDC_FRONTEND_CONTRACT) compound-literals ..
	$(CUPIDC_FRONTEND_CONTRACT) for-statements ..
	$(CUPIDC_FRONTEND_CONTRACT) if-statements ..
	$(CUPIDC_FRONTEND_CONTRACT) while-statements ..
	$(CUPIDC_FRONTEND_CONTRACT) do-statements ..
	$(CUPIDC_FRONTEND_CONTRACT) switch-statements ..
	$(CUPIDC_FRONTEND_CONTRACT) labels-and-goto ..
	$(CUPIDC_FRONTEND_CONTRACT) pointer-expressions ..
	$(CUPIDC_FRONTEND_CONTRACT) function-pointer-casts ..
	$(CUPIDC_FRONTEND_CONTRACT) pointer-arithmetic ..
	$(CUPIDC_FRONTEND_CONTRACT) pointer-comparisons ..
	$(CUPIDC_FRONTEND_CONTRACT) scalar-updates ..
	$(CUPIDC_FRONTEND_CONTRACT) function-specifiers ..
	$(CUPIDC_FRONTEND_CONTRACT) errors ..
	$(CUPIDC_FRONTEND_CONTRACT) scale ..
	$(CUPIDC_FRONTEND_CONTRACT) semantics ..
	$(CUPIDC_FRONTEND_CONTRACT) constants ..
	$(CUPIDC_FRONTEND_CONTRACT) boundaries ..
	$(CUPIDC_FRONTEND_CONTRACT) depth-declarator ..
	$(CUPIDC_FRONTEND_CONTRACT) depth-constant ..
	$(CUPIDC_FRONTEND_CONTRACT) depth-record ..

test-ir: check-test-sdk
	$(CUPIDC_IR_CONTRACT) active-leaf ..
	$(CUPIDC_IR_CONTRACT) section-attributes ..
	$(CUPIDC_IR_CONTRACT) unused-attributes ..
	$(CUPIDC_IR_CONTRACT) used-attributes ..
	$(CUPIDC_IR_CONTRACT) integer-updates ..
	$(CUPIDC_IR_CONTRACT) integer-compounds ..
	$(CUPIDC_IR_CONTRACT) integer-compound-conversions ..
	$(CUPIDC_IR_CONTRACT) integer-update-conversions ..
	$(CUPIDC_IR_CONTRACT) narrow-mutations ..
	$(CUPIDC_IR_CONTRACT) integer-mutation-rejections ..
	$(CUPIDC_IR_CONTRACT) pointer-member-loads ..
	$(CUPIDC_IR_CONTRACT) pointer-values ..
	$(CUPIDC_IR_CONTRACT) pointer-comparisons ..
	$(CUPIDC_IR_CONTRACT) pointer-conditions ..
	$(CUPIDC_IR_CONTRACT) pointer-arithmetic ..
	$(CUPIDC_IR_CONTRACT) function-pointers ..
	$(CUPIDC_IR_CONTRACT) function-pointer-casts ..
	$(CUPIDC_IR_CONTRACT) automatic-objects ..
	$(CUPIDC_IR_CONTRACT) block-externs ..
	$(CUPIDC_IR_CONTRACT) block-functions ..
	$(CUPIDC_IR_CONTRACT) block-enums ..
	$(CUPIDC_IR_CONTRACT) bit-field-stores ..
	$(CUPIDC_IR_CONTRACT) bit-field-promotions ..
	$(CUPIDC_IR_CONTRACT) bit-field-mutations ..
	$(CUPIDC_IR_CONTRACT) block-typedefs ..
	$(CUPIDC_IR_CONTRACT) aggregate-initializers ..
	$(CUPIDC_IR_CONTRACT) structure-values ..
	$(CUPIDC_IR_CONTRACT) compound-literals ..
	$(CUPIDC_IR_CONTRACT) old-style-empty-functions ..
	$(CUPIDC_IR_CONTRACT) variadic-callees ..
	$(CUPIDC_IR_CONTRACT) wide-variadics ..
	$(CUPIDC_IR_CONTRACT) floating-transport ..
	$(CUPIDC_IR_CONTRACT) floating-arithmetic ..
	$(CUPIDC_IR_CONTRACT) floating-comparisons ..
	$(CUPIDC_IR_CONTRACT) floating-conversions ..
	$(CUPIDC_IR_CONTRACT) wide-integer-floating ..
	$(CUPIDC_IR_CONTRACT) floating-truth ..
	$(CUPIDC_IR_CONTRACT) floating-updates ..
	$(CUPIDC_IR_CONTRACT) floating-scalars ..
	$(CUPIDC_IR_CONTRACT) static-long-double-arithmetic ..
	$(CUPIDC_IR_CONTRACT) inline-assembly ..
	$(CUPIDC_IR_CONTRACT) port-io-assembly ..
	$(CUPIDC_IR_CONTRACT) privileged-register-assembly ..
	$(CUPIDC_IR_CONTRACT) fxsave-assembly ..
	$(CUPIDC_IR_CONTRACT) legacy-port-assembly ..
	$(CUPIDC_IR_CONTRACT) state-memory-assembly ..
	$(CUPIDC_IR_CONTRACT) atomic-builtins ..
	$(CUPIDC_IR_CONTRACT) pointer-output-assembly ..
	$(CUPIDC_IR_CONTRACT) call-next-assembly ..
	$(CUPIDC_IR_CONTRACT) operand-free-assembly ..
	$(CUPIDC_IR_CONTRACT) kernel-start-assembly ..
	$(CUPIDC_IR_CONTRACT) narrow-values ..
	$(CUPIDC_IR_CONTRACT) void-casts ..
	$(CUPIDC_IR_CONTRACT) wide-returns ..
	$(CUPIDC_IR_CONTRACT) wide-conditions ..
	$(CUPIDC_IR_CONTRACT) wide-objects ..
	$(CUPIDC_IR_CONTRACT) wide-mutations ..
	$(CUPIDC_IR_CONTRACT) self-host-frontier ..

test-objects: check-test-sdk
	$(CUPIDC_OBJECT_CONTRACT) unsigned-rotate-leaves ..
	$(CUPIDC_OBJECT_CONTRACT) static-data ..
	$(CUPIDC_OBJECT_CONTRACT) section-attributes ..
	$(CUPIDC_OBJECT_CONTRACT) unused-attributes ..
	$(CUPIDC_OBJECT_CONTRACT) used-attributes ..
	$(CUPIDC_OBJECT_CONTRACT) integer-mutation ..
	$(CUPIDC_OBJECT_CONTRACT) pointer-values ..
	$(CUPIDC_OBJECT_CONTRACT) pointer-comparisons ..
	$(CUPIDC_OBJECT_CONTRACT) pointer-conditions ..
	$(CUPIDC_OBJECT_CONTRACT) pointer-arithmetic ..
	$(CUPIDC_OBJECT_CONTRACT) function-pointers ..
	$(CUPIDC_OBJECT_CONTRACT) function-pointer-casts ..
	$(CUPIDC_OBJECT_CONTRACT) automatic-objects ..
	$(CUPIDC_OBJECT_CONTRACT) block-externs ..
	$(CUPIDC_OBJECT_CONTRACT) block-functions ..
	$(CUPIDC_OBJECT_CONTRACT) block-enums ..
	$(CUPIDC_OBJECT_CONTRACT) bit-field-stores ..
	$(CUPIDC_OBJECT_CONTRACT) bit-field-promotions ..
	$(CUPIDC_OBJECT_CONTRACT) bit-field-mutations ..
	$(CUPIDC_OBJECT_CONTRACT) block-typedefs ..
	$(CUPIDC_OBJECT_CONTRACT) aggregate-initializers ..
	$(CUPIDC_OBJECT_CONTRACT) structure-values ..
	$(CUPIDC_OBJECT_CONTRACT) call-alignment ..
	$(CUPIDC_OBJECT_CONTRACT) block-statics ..
	$(CUPIDC_OBJECT_CONTRACT) compound-literals ..
	$(CUPIDC_OBJECT_CONTRACT) old-style-empty-functions ..
	$(CUPIDC_OBJECT_CONTRACT) variadic-callees ..
	$(CUPIDC_OBJECT_CONTRACT) wide-variadics ..
	$(CUPIDC_OBJECT_CONTRACT) floating-transport ..
	$(CUPIDC_OBJECT_CONTRACT) floating-arithmetic ..
	$(CUPIDC_OBJECT_CONTRACT) floating-comparisons ..
	$(CUPIDC_OBJECT_CONTRACT) floating-conversions ..
	$(CUPIDC_OBJECT_CONTRACT) floating-truth ..
	$(CUPIDC_OBJECT_CONTRACT) floating-updates ..
	$(CUPIDC_OBJECT_CONTRACT) floating-scalars ..
	$(CUPIDC_OBJECT_CONTRACT) static-long-double-arithmetic ..
	$(CUPIDC_OBJECT_CONTRACT) inline-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) port-io-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) privileged-register-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) fxsave-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) legacy-port-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) state-memory-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) atomic-builtins ..
	$(CUPIDC_OBJECT_CONTRACT) pointer-output-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) call-next-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) operand-free-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) kernel-start-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) dglibc-jump-assembly ..
	$(CUPIDC_OBJECT_CONTRACT) returns-twice-calls ..
	$(CUPIDC_OBJECT_CONTRACT) narrow-mutations ..
	$(CUPIDC_OBJECT_CONTRACT) narrow-values ..
	$(CUPIDC_OBJECT_CONTRACT) void-casts ..
	$(CUPIDC_OBJECT_CONTRACT) wide-returns ..
	$(CUPIDC_OBJECT_CONTRACT) wide-conditions ..
	$(CUPIDC_OBJECT_CONTRACT) wide-objects ..
	$(CUPIDC_OBJECT_CONTRACT) wide-mutations ..

test-self-host: check-test-sdk
	$(CUPIDC_OBJECT_CONTRACT_SLOW) self-host-frontier ..
	$(CUPIDC_OBJECT_CONTRACT) self-host-hosted-adapters ..
	$(CUPIDC_OBJECT_CONTRACT) self-host-hosted-profile-errors ..
	$(CUPIDC_OBJECT_CONTRACT) self-host-link-ctool-host .. \
		$(BUILD_DIR)/cupidc-ctool-host-smoke.elf
	$(CUPIDC_OBJECT_CONTRACT_SLOW) self-host-link-tools .. \
		$(BUILD_DIR)/cupidc-cupidasm.elf \
		$(BUILD_DIR)/cupidc-cupiddis.elf \
		$(BUILD_DIR)/cupidc-cupidld.elf \
		$(BUILD_DIR)/cupidc-cupidobj.elf \
		$(BUILD_DIR)/cupidc-cupidc.elf \
		$(BUILD_DIR)/cupidc-cupidbuild.elf \
		$(BUILD_DIR)/cupidc-runtime-contract.elf

test-machine: check-test-sdk
	$(ELF32_CONTRACT) writer-basic
	$(ELF32_CONTRACT) writer-model
	$(ELF32_CONTRACT) writer-errors
	$(ELF32_CONTRACT) reader-roundtrip
	$(ELF32_CONTRACT) reader-exec
	$(ELF32_CONTRACT) reader-exec-malformed
	$(ELF32_CONTRACT) reader-string-offsets
	$(ELF32_CONTRACT) reader-malformed
	$(X86_CONTRACT) inventory
	$(X86_CONTRACT) model
	$(X86_CONTRACT) catalogue
	$(X86_CONTRACT) decoder-index
	$(X86_CONTRACT) integer
	$(X86_CONTRACT) conditional-moves
	$(X86_CONTRACT) parity-setcc
	$(X86_CONTRACT) immediate-imul
	$(X86_CONTRACT) double-shift
	$(X86_CONTRACT) padding-nops
	$(X86_CONTRACT) clang-padding-nops
	$(X86_CONTRACT) addressing
	$(X86_CONTRACT) relocations
	$(X86_CONTRACT) system-simd
	$(X86_CONTRACT) active-surface
	$(X86_CONTRACT) errors
	$(CUPIDDIS_CONTRACT) raw
	$(CUPIDDIS_CONTRACT) map
	$(CUPIDDIS_CONTRACT) targets
	$(CUPIDDIS_CONTRACT) object
	$(CUPIDDIS_CONTRACT) exec
	$(CUPIDDIS_CONTRACT) nm
	$(CUPIDDIS_CONTRACT) errors

test-assembler: check-test-sdk
	$(CUPIDASM_CONTRACT) conditionals
	$(CUPIDASM_CONTRACT) raw-basic
	$(CUPIDASM_CONTRACT) raw-expressions
	$(CUPIDASM_CONTRACT) raw-source-contracts
	$(CUPIDASM_CONTRACT) object-basic
	$(CUPIDASM_CONTRACT) object-symbolic-immediate
	$(CUPIDASM_CONTRACT) object-entry
	$(CUPIDASM_CONTRACT) fixed-image
	$(CUPIDASM_CONTRACT) fixed-directives
	$(CUPIDASM_CONTRACT) alignment
	$(CUPIDASM_CONTRACT) include-resolution
	$(CUPIDASM_CONTRACT) errors
	$(CUPIDASM_CONTRACT) long-line
	$(CUPIDASM_DEMOS_CONTRACT) all
	$(CUPIDASM_KERNEL_ELF_CONTRACT) code-only
	$(CUPIDASM_KERNEL_ELF_CONTRACT) code-data-bss
	$(CUPIDASM_KERNEL_ELF_CONTRACT) linked-object
	$(CUPIDASM_KERNEL_ELF_CONTRACT) link-errors
	$(CUPIDASM_KERNEL_ELF_CONTRACT) errors
	$(CUPIDASM_KERNEL_ELF_CONTRACT) artifact-raw
	$(CUPIDASM_KERNEL_ELF_CONTRACT) artifact-relocatable
	$(CUPIDASM_KERNEL_ELF_CONTRACT) artifact-errors
	$(CUPIDASM_KERNEL_ELF_CONTRACT) artifact-publication

test-linker: check-test-sdk
	$(CUPIDOBJ_CONTRACT) wrap-basic
	$(CUPIDOBJ_CONTRACT) wrap-model
	$(CUPIDOBJ_CONTRACT) wrap-text
	$(CUPIDOBJ_CONTRACT) wrap-jpeg
	$(CUPIDOBJ_CONTRACT) extract-basic
	$(CUPIDOBJ_CONTRACT) extract-fallback
	$(CUPIDOBJ_CONTRACT) install-source
	$(CUPIDOBJ_CONTRACT) ksyms-source
	$(CUPIDOBJ_CONTRACT) disk-template
	$(CUPIDOBJ_CONTRACT) iso-fixture
	$(CUPIDOBJ_CONTRACT) profile-manifest
	$(CUPIDOBJ_CONTRACT) errors
	$(CUPIDLD_CONTRACT) fixed-basic
	$(CUPIDLD_CONTRACT) fixed-layout
	$(CUPIDLD_CONTRACT) pe32-fixed
	$(CUPIDLD_CONTRACT) pe32-imports
	$(CUPIDLD_CONTRACT) merge-symbols
	$(CUPIDLD_CONTRACT) merge-addends
	$(CUPIDLD_CONTRACT) script-layout
	$(CUPIDLD_CONTRACT) errors

# Generated C sources remain explicit materialization boundaries.  The hosted
# contract prerequisite completes first; one recipe then serializes the root
# build and execution even under parallel Make.  A missing file is not a skip.
test-cupidc-pp-active-generated: $(CONTRACT_MANIFEST) \
                                 $(CUPIDC_PP_ACTIVE_CASES)
	$(TOOLCHAIN_MANIFEST_CONTRACT)
	$(MAKE) -C .. $(patsubst ../%,%,$(CUPIDC_PP_GENERATED_SOURCES))
	$(CUPIDC_PP_CONTRACT) active-corpus-generated ..

clean:
	$(PYTHON) -c "import shutil; shutil.rmtree(r'$(BUILD_DIR)', ignore_errors=True)"

native-oracles: $(NATIVE_ORACLE_ARTIFACTS)

test-kernel-cupiddis-adapter: $(NATIVE_CUPIDDIS_KERNEL_ADAPTER_CONTRACT)
	$(NATIVE_CUPIDDIS_KERNEL_ADAPTER_CONTRACT)

test-cupidbuild-host-runner: $(NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT)
	$(NATIVE_CUPIDBUILD_HOST_RUNNER_CONTRACT) all

test-cupidbuild-jpeg: $(NATIVE_CUPIDBUILD_JPEG_CONTRACT)
	$(NATIVE_CUPIDBUILD_JPEG_CONTRACT)

test-cupidbuild-user-elf:
	$(PYTHON) -m unittest discover -v -s ../tests -t .. \
		-p test_cupidbuild_user_elf.py

print-bootstrap-artifacts:
	@$(PYTHON) -c "import json,sys; print(json.dumps(sys.argv[1:]))" $(BOOTSTRAP_ARTIFACTS)

.PHONY: all test test-cupidc-pp-active-generated \
	test-kernel-cupiddis-adapter test-cupidbuild-host-runner \
	test-cupidbuild-jpeg test-cupidbuild-user-elf \
	native-oracles clean \
        print-bootstrap-artifacts
endif
