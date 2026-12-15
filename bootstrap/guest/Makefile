ifneq ($(wildcard ../../toolchain/shared/ctool.cc),)
ENTRY_ROOT := ../..
ENTRY_ARGS := -C bootstrap/guest
ENTRY_DEFAULT := all
include $(ENTRY_ROOT)/bootstrap/host/entry.mk
else
.SUFFIXES:
.DEFAULT_GOAL := all

ROOT := $(abspath ../..)
ifeq ($(OS),Windows_NT)
PYTHON ?= python
SEED_TARGET := i386-windows
SEED_SUFFIX := exe
else
PYTHON ?= python3
SEED_TARGET := i386-linux
SEED_SUFFIX := elf
endif
SEED_DIR := ../../bootstrap/seeds/$(SEED_TARGET)
SEED_MANIFEST := $(SEED_DIR)/manifest.json
SEED_RELEASE := ../../bootstrap/seeds/release.json
SEED_TOOLS := cupidasm cupidbuild cupidc cupiddis cupidld cupidobj
SEED_INPUTS := $(SEED_MANIFEST) $(SEED_RELEASE) $(addprefix $(SEED_DIR)/,$(addsuffix .$(SEED_SUFFIX),$(SEED_TOOLS)))
RUN := "$(abspath $(SEED_DIR)/cupidbuild.$(SEED_SUFFIX))" run --root "$(ROOT)" \
	--seed-manifest "$(abspath $(SEED_MANIFEST))" --seed-release "$(abspath $(SEED_RELEASE))" --timeout 600

TOOLCHAIN := ../../toolchain
BUILD := ../../build/guest-engine
ENGINE := $(BUILD)/cupidc-engine.elf
CORE := ctool elf32 x86 cupidc_pp cupidc_type cupidc_frontend cupidc_ir cupidc_emit
PEERS := cupidasm cupiddis cupidobj
CUPIDOBJ_FRAGMENTS := cupidobj_install_sources.inc cupidobj_iso.inc cupidobj_profile_manifest.inc
COMPILER_MODULES := cupidc_emit_asm cupidc_emit_asm_registers cupidc_emit_asm_x87 cupidc_emit_calls cupidc_emit_data cupidc_emit_file_assembly cupidc_emit_float cupidc_emit_functions cupidc_emit_instructions cupidc_emit_types cupidc_emit_wide cupidc_emit_x86 cupidc_frontend_addresses cupidc_frontend_assembly_operands cupidc_frontend_assembly_validation cupidc_frontend_attributes cupidc_frontend_bindings cupidc_frontend_composite cupidc_frontend_constant_expression cupidc_frontend_conversions cupidc_frontend_declarations cupidc_frontend_declarators cupidc_frontend_definitions cupidc_frontend_floating_constants cupidc_frontend_initializers cupidc_frontend_layout_queries cupidc_frontend_literals cupidc_frontend_operators cupidc_frontend_postfix cupidc_frontend_publish cupidc_frontend_statements cupidc_frontend_static_values cupidc_frontend_syntax_nodes cupidc_frontend_types
IR_MODULES := cupidc_ir_assembly cupidc_ir_types cupidc_ir_stack cupidc_ir_expressions cupidc_ir_arithmetic cupidc_ir_stores cupidc_ir_initializers cupidc_ir_control cupidc_ir_functions
PP_MODULES := cupidc_pp_lex cupidc_pp_expand cupidc_pp_condition cupidc_pp_directives
PP_OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(PP_MODULES)))
COMPILER_OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(COMPILER_MODULES)))
IR_OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(IR_MODULES)))
CORE_OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(CORE))) $(PP_OBJECTS) $(IR_OBJECTS) $(COMPILER_OBJECTS)
X86_SPLIT_OBJECTS := $(addprefix $(BUILD)/,x86_decode.o x86_encode.o)
CUPIDASM_SPLIT_OBJECTS := $(addprefix $(BUILD)/,cupidasm_elf.o cupidasm_expr.o cupidasm_layout.o cupidasm_lex.o cupidasm_parse.o cupidasm_raw.o)
CUPIDDIS_SPLIT_OBJECTS := $(addprefix $(BUILD)/,cupiddis_order.o cupiddis_policy.o cupiddis_raw.o cupiddis_render_code.o cupiddis_render_metadata.o)
PEER_OBJECTS := $(addprefix $(BUILD)/,$(addsuffix .o,$(PEERS)))
OBJECTS := $(CORE_OBJECTS) $(X86_SPLIT_OBJECTS) $(BUILD)/cupidc_engine.o
HOST_HEADERS := $(wildcard $(TOOLCHAIN)/hosted/i386-linux/include/*.h)
HEADERS := $(addprefix $(TOOLCHAIN)/,$(addsuffix .h,$(CORE))) $(TOOLCHAIN)/x86_internal.h $(TOOLCHAIN)/cupidc/guest/cupidc_engine.h $(HOST_HEADERS)
GUEST_JOB_HEADERS := $(TOOLCHAIN)/shared/guest/guest_job.h ../../user/cupid.h
GUEST_BUILD_HEADERS := $(TOOLCHAIN)/shared/guest/guest_build.h $(GUEST_JOB_HEADERS)
PUBLISH := /build/guest-engine
ENGINE_LINK := $(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01100000 --entry ctool_c_engine_compile
CFLAGS := --root "$(ROOT)" --gnu --freestanding -I /toolchain --include-angle /toolchain/hosted/i386-linux/include

.PHONY: all peer-objects
all: $(ENGINE)
peer-objects: $(PEER_OBJECTS)

$(BUILD):
ifeq ($(OS),Windows_NT)
	if not exist "$(subst /,\,$@)\." mkdir "$(subst /,\,$@)"
else
	test ! -L ../../build && test ! -L "$@" && mkdir -p "$@"
endif

$(CORE_OBJECTS): $(HEADERS)
$(PEER_OBJECTS) $(CUPIDASM_SPLIT_OBJECTS) $(CUPIDDIS_SPLIT_OBJECTS): $(TOOLCHAIN)/ctool.h $(TOOLCHAIN)/elf32.h
$(BUILD)/cupidasm.o: $(TOOLCHAIN)/cupidasm_internal.h
$(BUILD)/cupiddis.o: $(TOOLCHAIN)/cupiddis_internal.h
$(BUILD)/cupidasm.o $(CUPIDASM_SPLIT_OBJECTS) $(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS): $(TOOLCHAIN)/x86.h
$(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS): $(TOOLCHAIN)/pe32.h $(TOOLCHAIN)/pe32_impl.h
$(BUILD)/cupidobj.o: $(addprefix $(TOOLCHAIN)/,$(CUPIDOBJ_FRAGMENTS))

$(BUILD)/cupidc_pp.o $(PP_OBJECTS): $(TOOLCHAIN)/cupidc_pp_internal.h
$(BUILD)/cupidc_ir.o $(IR_OBJECTS): $(TOOLCHAIN)/cupidc_ir_internal.h
$(BUILD)/cupidc_emit.o $(filter $(BUILD)/cupidc_emit_%,$(COMPILER_OBJECTS)): $(TOOLCHAIN)/cupidc_emit_internal.h
$(BUILD)/cupidc_frontend.o $(filter $(BUILD)/cupidc_frontend_%,$(COMPILER_OBJECTS)): $(TOOLCHAIN)/cupidc_frontend_internal.h
$(PP_OBJECTS) $(IR_OBJECTS) $(COMPILER_OBJECTS): $(BUILD)/%.o: $(TOOLCHAIN)/%.cc Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(filter-out $(PP_OBJECTS) $(IR_OBJECTS) $(COMPILER_OBJECTS),$(CORE_OBJECTS)) $(PEER_OBJECTS): $(BUILD)/%.o: $(TOOLCHAIN)/%.cc $(TOOLCHAIN)/%.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(X86_SPLIT_OBJECTS): $(BUILD)/%.o: $(TOOLCHAIN)/%.cc $(TOOLCHAIN)/x86_internal.h $(TOOLCHAIN)/x86.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(CUPIDASM_SPLIT_OBJECTS): $(BUILD)/%.o: $(TOOLCHAIN)/%.cc $(TOOLCHAIN)/cupidasm_internal.h $(TOOLCHAIN)/cupidasm.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(CUPIDDIS_SPLIT_OBJECTS): $(BUILD)/%.o: $(TOOLCHAIN)/%.cc $(TOOLCHAIN)/cupiddis_internal.h $(TOOLCHAIN)/cupiddis.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(BUILD)/cupidc_engine.o: $(TOOLCHAIN)/cupidc/guest/cupidc_engine.cc $(HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/cupidc/guest/cupidc_engine.cc -o $(PUBLISH)/cupidc_engine.o

$(ENGINE): $(OBJECTS) Makefile $(SEED_INPUTS)
	$(ENGINE_LINK) -o "$(abspath $@)" $(foreach obj,$(OBJECTS),"$(abspath $(obj))")

GUEST_COMPILER := $(BUILD)/cupidc-guest.elf
GUEST_ENTRY := cupidc_guest_run
GUEST_SUPPORT := $(BUILD)/guest_job.o
GUEST_COMPILER_OBJECTS := $(OBJECTS) $(GUEST_SUPPORT) $(addprefix $(BUILD)/,cupidc_guest.o cupidc_bundle.o cupidobj.o)
GUEST_ASSEMBLER := $(BUILD)/cupidasm-guest.elf
GUEST_ASSEMBLER_CORE := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/x86.o $(X86_SPLIT_OBJECTS) \
    $(BUILD)/cupidasm.o $(CUPIDASM_SPLIT_OBJECTS) $(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS) $(GUEST_SUPPORT)
GUEST_ASSEMBLER_OBJECTS := $(GUEST_ASSEMBLER_CORE) $(BUILD)/cupidasm_guest.o
GUEST_DISASSEMBLER := $(BUILD)/cupiddis-guest.elf
GUEST_DISASSEMBLER_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/x86.o $(X86_SPLIT_OBJECTS) \
    $(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS) $(GUEST_SUPPORT) $(BUILD)/cupiddis_guest.o
GUEST_RAW := $(BUILD)/cupidraw-guest.elf
GUEST_RAW_OBJECTS := $(GUEST_ASSEMBLER_CORE) $(BUILD)/guest_raw_assembly.o
GUEST_BUILD := $(BUILD)/cupidbuild-guest.elf
GUEST_MEDIA_BUILD := $(BUILD)/cupidbuild-media.elf
GUEST_BUILD_OBJECTS := $(GUEST_COMPILER_OBJECTS) $(addprefix $(BUILD)/,cupidld.o cupidld_guest.o cupidbuild_guest.o \
    cupidbuild_kernel.o cupidbuild_project.o cupidasm.o) $(CUPIDASM_SPLIT_OBJECTS) \
    $(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS) $(addprefix $(BUILD)/,cupidasm_guest.o guest_raw_assembly.o cupidinstall_guest.o \
    cupidksyms_guest.o cupidobj_guest.o cupiddisk_guest.o fat16_stage.o fat16_names.o cupiddis_guest.o)
GUEST_LINKER := $(BUILD)/cupidld-guest.elf
GUEST_LINKER_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/cupidld.o \
    $(GUEST_SUPPORT) $(BUILD)/cupidld_guest.o
GUEST_OBJECT := $(BUILD)/cupidobj-guest.elf
GUEST_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/cupidobj.o \
    $(GUEST_SUPPORT) $(BUILD)/cupidobj_guest.o
GUEST_INSTALL := $(BUILD)/cupidinstall-guest.elf
GUEST_INSTALL_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/cupidobj.o \
    $(GUEST_SUPPORT) $(BUILD)/cupidinstall_guest.o

GUEST_KSYMS := $(BUILD)/cupidksyms-guest.elf
GUEST_KSYMS_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/x86.o $(X86_SPLIT_OBJECTS) \
    $(BUILD)/cupiddis.o $(CUPIDDIS_SPLIT_OBJECTS) $(BUILD)/cupidobj.o $(GUEST_SUPPORT) $(BUILD)/cupidksyms_guest.o
GUEST_DISK := $(BUILD)/cupiddisk-guest.elf
GUEST_DISK_OBJECTS := $(BUILD)/ctool.o $(BUILD)/elf32.o $(BUILD)/cupidobj.o \
    $(GUEST_SUPPORT) $(addprefix $(BUILD)/,cupiddisk_guest.o fat16_stage.o fat16_names.o)

.PHONY: guest-compiler guest-assembler guest-disassembler guest-raw guest-linker guest-build guest-media-build guest-object guest-install guest-ksyms guest-disk
guest-compiler: $(GUEST_COMPILER)
guest-assembler: $(GUEST_ASSEMBLER)
guest-disassembler: $(GUEST_DISASSEMBLER)
guest-raw: $(GUEST_RAW)
guest-linker: $(GUEST_LINKER)
guest-build: $(GUEST_BUILD)

.PHONY: guest-tools
guest-tools: guest-assembler guest-build guest-compiler guest-disassembler guest-linker guest-object

.PHONY: guest-checkout
guest-checkout: $(BUILD)/checkout.elf

$(BUILD)/checkout.o: workdisk/checkout.cc ../../user/cupid.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I / -c /bootstrap/guest/workdisk/checkout.cc -o $(PUBLISH)/checkout.o

$(BUILD)/checkout.elf: $(BUILD)/checkout.o Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01c00000 --entry checkout_archive_run \
		-o "$(abspath $@)" "$(abspath $<)"
guest-media-build: $(GUEST_MEDIA_BUILD)

$(addprefix $(BUILD)/,cupidbuild_guest.o cupidbuild_kernel.o cupidbuild_project.o): $(BUILD)/%.o: $(TOOLCHAIN)/cupidbuild/guest/%.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidbuild/guest/$*.cc -o $(PUBLISH)/$*.o

$(GUEST_BUILD): GUEST_BUILD_ENTRY := cupidbuild_guest_run
$(GUEST_MEDIA_BUILD): GUEST_BUILD_ENTRY := cupidbuild_media_run
$(GUEST_BUILD) $(GUEST_MEDIA_BUILD): $(GUEST_BUILD_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry $(GUEST_BUILD_ENTRY) \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")
guest-object: $(GUEST_OBJECT)
guest-install: $(GUEST_INSTALL)
guest-ksyms: $(GUEST_KSYMS)
guest-disk: $(GUEST_DISK)

$(BUILD)/cupidc_guest.o: $(TOOLCHAIN)/cupidc/guest/cupidc_guest.cc $(TOOLCHAIN)/cupidc/guest/cupidc_bundle.h $(GUEST_BUILD_HEADERS) $(HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidc/guest/cupidc_guest.cc -o $(PUBLISH)/cupidc_guest.o

$(BUILD)/cupidc_bundle.o: $(TOOLCHAIN)/cupidc/guest/cupidc_bundle.cc $(TOOLCHAIN)/cupidc/guest/cupidc_bundle.h $(GUEST_JOB_HEADERS) $(HEADERS) $(TOOLCHAIN)/cupidobj.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidc/guest/cupidc_bundle.cc -o $(PUBLISH)/cupidc_bundle.o

$(GUEST_COMPILER): $(GUEST_COMPILER_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry $(GUEST_ENTRY) \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/guest_job.o: $(TOOLCHAIN)/shared/guest/guest_job.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/shared/guest/guest_job.cc -o $(PUBLISH)/guest_job.o

$(BUILD)/cupidasm_guest.o: $(TOOLCHAIN)/cupidasm/guest/cupidasm_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidasm.h $(TOOLCHAIN)/cupiddis.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/x86.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidasm/guest/cupidasm_guest.cc -o $(PUBLISH)/cupidasm_guest.o

$(GUEST_ASSEMBLER): $(GUEST_ASSEMBLER_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidasm_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupiddis_guest.o: $(TOOLCHAIN)/cupiddis/guest/cupiddis_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupiddis.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/x86.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupiddis/guest/cupiddis_guest.cc -o $(PUBLISH)/cupiddis_guest.o

$(GUEST_DISASSEMBLER): $(GUEST_DISASSEMBLER_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupiddis_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/guest_raw_assembly.o: $(TOOLCHAIN)/cupidasm/guest/guest_raw_assembly.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidasm.h $(TOOLCHAIN)/cupiddis.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/x86.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidasm/guest/guest_raw_assembly.cc -o $(PUBLISH)/guest_raw_assembly.o

$(GUEST_RAW): $(GUEST_RAW_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidraw_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidld.o: $(TOOLCHAIN)/cupidld.cc $(TOOLCHAIN)/cupidld.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/cupidld.cc -o $(PUBLISH)/cupidld.o

$(BUILD)/cupidld_guest.o: $(TOOLCHAIN)/cupidld/guest/cupidld_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidld.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidld/guest/cupidld_guest.cc -o $(PUBLISH)/cupidld_guest.o

$(GUEST_LINKER): $(GUEST_LINKER_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidld_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidobj_guest.o: $(TOOLCHAIN)/cupidobj/guest/cupidobj_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidbuild_jpeg.h $(TOOLCHAIN)/cupidobj.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidobj/guest/cupidobj_guest.cc -o $(PUBLISH)/cupidobj_guest.o

$(GUEST_OBJECT): $(GUEST_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidobj_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidinstall_guest.o: $(TOOLCHAIN)/cupidobj/guest/cupidinstall_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidobj.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidobj/guest/cupidinstall_guest.cc -o $(PUBLISH)/cupidinstall_guest.o

$(GUEST_INSTALL): $(GUEST_INSTALL_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidinstall_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidksyms_guest.o: $(TOOLCHAIN)/cupiddis/guest/cupidksyms_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupiddis.h $(TOOLCHAIN)/cupidobj.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/pe32.h $(TOOLCHAIN)/x86.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupiddis/guest/cupidksyms_guest.cc -o $(PUBLISH)/cupidksyms_guest.o

$(GUEST_KSYMS): $(GUEST_KSYMS_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupidksyms_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/fat16_names.o: $(TOOLCHAIN)/fat16_name_profiles.inc

$(BUILD)/fat16_stage.o $(BUILD)/fat16_names.o: $(BUILD)/%.o: $(TOOLCHAIN)/%.cc $(TOOLCHAIN)/%.h $(TOOLCHAIN)/fat16_stage.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/$*.cc -o $(PUBLISH)/$*.o

$(BUILD)/cupiddisk_guest.o: $(TOOLCHAIN)/fat16_names.h $(TOOLCHAIN)/fat16_stage.h
$(BUILD)/cupiddisk_guest.o: $(TOOLCHAIN)/cupidbuild/guest/cupiddisk_guest.cc $(GUEST_BUILD_HEADERS) $(TOOLCHAIN)/cupidobj.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -I /user -c /toolchain/cupidbuild/guest/cupiddisk_guest.cc -o $(PUBLISH)/cupiddisk_guest.o

$(GUEST_DISK): $(GUEST_DISK_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x01e00000 --entry cupiddisk_guest_run \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

# Preserve repository-relative paths so the guest can use the same logical
# source and include names as the checked host compiler.
ISO := $(BUILD)/engsrc.iso
GUEST_TOOLS := cupidasm cupidbuild cupidc cupiddis cupidld cupidobj shared
ISO_DIRS := bootstrap bootstrap/guest toolchain toolchain/hosted \
	$(addprefix toolchain/,$(GUEST_TOOLS)) $(addprefix toolchain/,$(addsuffix /guest,$(GUEST_TOOLS))) \
	toolchain/hosted/i386-linux toolchain/hosted/i386-linux/include user
ISO_PEER_SOURCES := $(addprefix toolchain/,$(addsuffix .cc,$(PEERS)) \
	$(addsuffix .h,$(PEERS)) $(CUPIDOBJ_FRAGMENTS) pe32.h pe32_impl.h)
ISO_SOURCES := $(addprefix toolchain/,$(addsuffix .cc,$(CORE))) \
	$(addprefix toolchain/cupidasm/guest/,cupidasm_guest.cc guest_raw_assembly.cc) \
	$(addprefix toolchain/cupidbuild/guest/,cupidbuild_guest.cc cupidbuild_kernel.cc cupidbuild_project.cc cupiddisk_guest.cc) \
	$(addprefix toolchain/cupidc/guest/,cupidc_engine.cc cupidc_bundle.cc cupidc_bundle.h cupidc_guest.cc) \
	$(addprefix toolchain/cupiddis/guest/,cupiddis_guest.cc cupidksyms_guest.cc) \
	$(addprefix toolchain/cupidld/guest/,cupidld_guest.cc) \
	$(addprefix toolchain/cupidobj/guest/,cupidobj_guest.cc cupidinstall_guest.cc) \
	$(addprefix toolchain/shared/guest/,guest_job.cc guest_job.h guest_build.h) \
	bootstrap/guest/TOOLS.CTXT \
	toolchain/fat16_names.cc toolchain/fat16_names.h toolchain/fat16_name_profiles.inc \
	toolchain/fat16_stage.cc toolchain/fat16_stage.h \
	toolchain/cupidbuild_jpeg.h toolchain/cupidld.cc toolchain/cupidld.h user/cupid.h $(ISO_PEER_SOURCES) \
	$(patsubst ../../%,%,$(HEADERS))
ISO_ENGINE := cupidc-engine.elf

ISO_LINUX_SEED_DIR := ../../bootstrap/seeds/i386-linux
ISO_WINDOWS_SEED_DIR := ../../bootstrap/seeds/i386-windows
ISO_SEEDS := $(addprefix $(ISO_LINUX_SEED_DIR)/,manifest.json $(addsuffix .elf,$(SEED_TOOLS))) \
	$(addprefix $(ISO_WINDOWS_SEED_DIR)/,manifest.json $(addsuffix .exe,$(SEED_TOOLS))) $(SEED_RELEASE)
ISO_PUBLISHER := $(abspath $(SEED_DIR)/cupidbuild.$(SEED_SUFFIX))
ISO_ARGUMENTS := "$(ISO_PUBLISHER)" "$(ROOT)" "$(abspath $(ENGINE))" "$(abspath $(ISO))" \
	$(sort $(ISO_DIRS) $(ISO_SOURCES) $(ISO_ENGINE))

.PHONY: source-iso check-source-iso
source-iso: $(ISO)

check-source-iso: $(ISO)
	$(PYTHON) check_source_iso.py $(ISO_ARGUMENTS)

$(ISO): $(ENGINE) $(addprefix ../../,$(ISO_SOURCES)) Makefile source_iso.py $(ISO_SEEDS)
	$(PYTHON) source_iso.py $(ISO_ARGUMENTS)

ifneq ($(OS),Windows_NT)
LINUX_CONTRACT := $(BUILD)/engine-linux-contract.elf
LINUX_CONTRACT_OBJECTS := $(addprefix $(BUILD)/,start.o linux_runtime.o ctool_host.o \
	engine_linux_contract.o engine_image.o ctool.o elf32.o)
HOSTED_CFLAGS := --root "$(ROOT)" --gnu -I /toolchain --include-angle /toolchain/hosted/i386-linux/include

GUEST_LINUX_CONTRACT := $(BUILD)/cupidc-guest-linux-contract.elf
GUEST_LINUX_OBJECTS := $(GUEST_COMPILER_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o ctool_host.o \
	cupidc_guest_linux_contract.o)

.PHONY: check-guest-compiler
check-guest-compiler: $(GUEST_COMPILER) $(GUEST_LINUX_CONTRACT)
	$(PYTHON) check_guest_compiler.py "$(ROOT)"

$(GUEST_LINUX_CONTRACT): $(GUEST_LINUX_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidc_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidc_guest_linux_contract.o

GUEST_BUILD_CONTRACT := $(BUILD)/cupidbuild-guest-linux-contract.elf
GUEST_BUILD_CONTRACT_OBJECTS := $(GUEST_BUILD_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidbuild_guest_linux_contract.o)

.PHONY: check-guest-build check-project-layout
check-project-layout:
	$(PYTHON) check_guest_source_plan.py --check-project-layout

check-guest-build: $(GUEST_BUILD) $(GUEST_MEDIA_BUILD) $(GUEST_BUILD_CONTRACT)
	$(PYTHON) check_guest_build.py

$(BUILD)/checkout_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) \
	$(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=checkout_archive_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/checkout_linux_contract.o

$(BUILD)/checkout-linux-contract.elf: $(addprefix $(BUILD)/,start.o linux_runtime.o ctool_host.o ctool.o \
	guest_job.o checkout_linux_contract.o checkout.o) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

.PHONY: check-guest-checkout
check-guest-checkout: guest-checkout $(BUILD)/checkout-linux-contract.elf
	$(PYTHON) check_guest_checkout.py --native

.PHONY: check-guest-disassembler
check-guest-disassembler: $(GUEST_DISASSEMBLER) $(GUEST_BUILD_CONTRACT)
	$(PYTHON) check_guest_disassembler.py

$(GUEST_BUILD_CONTRACT): $(GUEST_BUILD_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidbuild_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidbuild_guest_run \
		-D CUPID_TEST_GUEST_MEDIA_ENTRY=cupidbuild_media_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidbuild_guest_linux_contract.o

GUEST_LINKER_CONTRACT := $(BUILD)/cupidld-guest-linux-contract.elf
GUEST_LINKER_CONTRACT_OBJECTS := $(GUEST_LINKER_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidld_guest_linux_contract.o)

.PHONY: check-guest-linker
check-guest-linker: $(GUEST_LINKER) $(GUEST_LINKER_CONTRACT)
	$(PYTHON) check_guest_linker.py "$(ROOT)"

$(GUEST_LINKER_CONTRACT): $(GUEST_LINKER_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidld_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidld_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidld_guest_linux_contract.o

GUEST_OBJECT_CONTRACT := $(BUILD)/cupidobj-guest-linux-contract.elf
GUEST_OBJECT_CONTRACT_OBJECTS := $(GUEST_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidobj_guest_linux_contract.o)

.PHONY: check-guest-object
check-guest-object: $(GUEST_OBJECT) $(GUEST_OBJECT_CONTRACT)
	$(PYTHON) check_guest_object.py "$(ROOT)"

$(GUEST_OBJECT_CONTRACT): $(GUEST_OBJECT_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidobj_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidobj_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidobj_guest_linux_contract.o

GUEST_RAW_CONTRACT := $(BUILD)/cupidraw-linux-contract.elf
GUEST_RAW_CONTRACT_OBJECTS := $(GUEST_RAW_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidraw_guest_linux_contract.o)

.PHONY: check-guest-raw
check-guest-raw: $(GUEST_RAW) $(GUEST_RAW_CONTRACT)
	$(PYTHON) check_guest_raw_assembly.py "$(ROOT)" "$(abspath $(GUEST_RAW_CONTRACT))"

$(GUEST_RAW_CONTRACT): $(GUEST_RAW_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidraw_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidraw_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidraw_guest_linux_contract.o

GUEST_INSTALL_CONTRACT := $(BUILD)/cupidinstall-guest-linux-contract.elf
GUEST_INSTALL_CONTRACT_OBJECTS := $(GUEST_INSTALL_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidinstall_guest_linux_contract.o)

.PHONY: check-guest-install
check-guest-install: $(GUEST_INSTALL) $(GUEST_INSTALL_CONTRACT)
	$(PYTHON) check_guest_install.py "$(ROOT)" "$(abspath $(GUEST_INSTALL_CONTRACT))"

$(GUEST_INSTALL_CONTRACT): $(GUEST_INSTALL_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidinstall_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidinstall_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidinstall_guest_linux_contract.o

GUEST_KSYMS_CONTRACT := $(BUILD)/cupidksyms-guest-linux-contract.elf
GUEST_KSYMS_CONTRACT_OBJECTS := $(GUEST_KSYMS_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupidksyms_guest_linux_contract.o)

.PHONY: check-guest-ksyms
check-guest-ksyms: $(GUEST_KSYMS) $(GUEST_KSYMS_CONTRACT)
	$(PYTHON) check_guest_ksyms.py "$(ROOT)"

$(GUEST_KSYMS_CONTRACT): $(GUEST_KSYMS_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupidksyms_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupidksyms_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupidksyms_guest_linux_contract.o

GUEST_DISK_CONTRACT := $(BUILD)/cupiddisk-guest-linux-contract.elf
GUEST_DISK_CONTRACT_OBJECTS := $(GUEST_DISK_OBJECTS) $(addprefix $(BUILD)/,start.o linux_runtime.o \
	ctool_host.o cupiddisk_guest_linux_contract.o)

.PHONY: check-guest-disk
check-guest-disk: $(GUEST_DISK) $(GUEST_DISK_CONTRACT)
	$(PYTHON) check_guest_disk.py "$(ROOT)"

$(GUEST_DISK_CONTRACT): $(GUEST_DISK_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(filter %.o,$^),"$(abspath $(obj))")

$(BUILD)/cupiddisk_guest_linux_contract.o: cupidc_guest_linux_contract.cc $(GUEST_JOB_HEADERS) $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -I /user -D CUPID_TEST_GUEST_ENTRY=cupiddisk_guest_run \
		-c /bootstrap/guest/cupidc_guest_linux_contract.cc -o $(PUBLISH)/cupiddisk_guest_linux_contract.o

.PHONY: check-load check-linux
check-load: $(ENGINE) $(LINUX_CONTRACT)
	$(PYTHON) check_fixed_point.py "$(ROOT)" --load-only

check-linux: $(ENGINE) $(LINUX_CONTRACT)
	$(PYTHON) check_fixed_point.py "$(ROOT)" $(CORE) -- $(ENGINE_LINK)

$(LINUX_CONTRACT): $(LINUX_CONTRACT_OBJECTS) Makefile $(SEED_INPUTS)
	$(RUN) --tool cupidld -- -m elf_i386 --text-address 0x08048000 --entry _start \
		-o "$(abspath $@)" $(foreach obj,$(LINUX_CONTRACT_OBJECTS),"$(abspath $(obj))")

$(BUILD)/engine_linux_contract.o: engine_linux_contract.cc engine_image.h $(HEADERS) $(TOOLCHAIN)/ctool_host.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -c /bootstrap/guest/engine_linux_contract.cc -o $(PUBLISH)/engine_linux_contract.o

$(BUILD)/engine_image.o: engine_image.cc engine_image.h $(TOOLCHAIN)/elf32.h $(TOOLCHAIN)/ctool.h Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /bootstrap/guest/engine_image.cc -o $(PUBLISH)/engine_image.o

$(BUILD)/ctool_host.o: $(TOOLCHAIN)/ctool_host.cc $(TOOLCHAIN)/ctool_host.h $(TOOLCHAIN)/ctool.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(HOSTED_CFLAGS) -c /toolchain/ctool_host.cc -o $(PUBLISH)/ctool_host.o

$(BUILD)/linux_runtime.o: $(TOOLCHAIN)/hosted/i386-linux/runtime.cc $(TOOLCHAIN)/path_encoding.h $(HOST_HEADERS) Makefile $(SEED_INPUTS) | $(BUILD)
	$(RUN) --tool cupidc -- $(CFLAGS) -c /toolchain/hosted/i386-linux/runtime.cc -o $(PUBLISH)/linux_runtime.o

$(BUILD)/start.o: $(TOOLCHAIN)/hosted/i386-linux/start.asm Makefile $(SEED_INPUTS) | $(BUILD)
	"$(abspath $(SEED_DIR)/cupidbuild.$(SEED_SUFFIX))" assemble-cupidasm-object \
		--root "$(ROOT)" --seed-manifest "$(abspath $(SEED_MANIFEST))" \
		--seed-release "$(abspath $(SEED_RELEASE))" \
		--source toolchain/hosted/i386-linux/start.asm --output build/guest-engine/start.o
endif
endif
