ifneq ($(if $(filter layout build/%,$(MAKECMDGOALS)),,$(wildcard ./toolchain/shared/ctool.cc)),)
ENTRY_ROOT := .
ENTRY_ARGS := -f bootstrap/host/Makefile
ENTRY_DEFAULT := verify
include $(ENTRY_ROOT)/bootstrap/host/entry.mk
else
.SUFFIXES:
.DEFAULT_GOAL := verify
ROOT := $(CURDIR)
ifeq ($(OS),Windows_NT)
TARGET := i386-windows
EXT := exe
else
TARGET := i386-linux
EXT := elf
endif
SEED := bootstrap/seeds/$(TARGET)
OUT := build/host-$(TARGET)
DRIVER := $(OUT)/cupidbuild-bootstrap.$(EXT)
TOOLS := cupidbuild cupidc cupidld cupidobj cupidasm cupiddis
INPUTS := bootstrap/seeds/release.json $(SEED)/manifest.json $(addprefix $(SEED)/,$(addsuffix .$(EXT),$(TOOLS)))
BUILD := "$(ROOT)/$(SEED)/cupidbuild.$(EXT)"
CHECK := --root "$(ROOT)" --seed-manifest "$(ROOT)/$(SEED)/manifest.json" --seed-release "$(ROOT)/bootstrap/seeds/release.json"
RUN := $(BUILD) run $(CHECK) --timeout 600
COMPILE := $(RUN) --tool cupidc -- --root "$(ROOT)" -I /toolchain --include-angle /toolchain/hosted/i386-linux/include
HOST := toolchain/hosted/$(TARGET)
HEADERS := $(wildcard toolchain/*.h toolchain/hosted/i386-linux/include/*.h)
# The checked seeds still consume their original logical names. Only the
# layout helper builds directly from the reorganized checkout.
ifneq ($(wildcard toolchain/shared/ctool.cc),)
COMPILE += -I /toolchain/shared -I /toolchain/cupidbuild/host -I /toolchain/cupidbuild
HEADERS += $(wildcard toolchain/shared/*.h toolchain/cupidbuild/host/*.h toolchain/cupidbuild/*.h)
vpath %.cc toolchain/shared toolchain/cupidbuild/host
$(OUT)/cupidbuild_host.o: $(wildcard toolchain/cupidbuild/host/*.inc)
$(OUT)/%.o: toolchain/shared/%.cc
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(OUT)/%.o: toolchain/cupidbuild/host/%.cc
	$(COMPILE) $(FLAGS) -c /$< -o /$@
endif
CORE := driver observed_file object_receipt cupidbuild_host path_encoding seed_manifest seed_release contract_parse_internal runtime
$(OUT)/seed_manifest.o: FLAGS := -D CUPIDBUILD_SDK_SEED_PROFILE=1
$(OUT)/runtime.o: FLAGS := --gnu
ifeq ($(OS),Windows_NT)
$(OUT)/runtime.o: toolchain/hosted/i386-linux/runtime.cc
$(OUT)/runtime.o: FLAGS += -D CUPID_WINDOWS_UTF8=1
$(OUT)/layout.o $(OUT)/driver.o $(OUT)/observed_file.o $(OUT)/object_receipt.o $(OUT)/cupidbuild_host.o $(OUT)/publication_runtime.o: FLAGS := -D _WIN32=1
$(OUT)/windows_utf8.o: FLAGS := --gnu -D _WIN32=1 -D CUPID_WINDOWS_BUILD=1 -D CUPID_WINDOWS_LONG_PATHS=1
CORE += publication_runtime windows_utf8
HOST_STARTUP := utf8_tool_start utf8_publication_start utf8_cupidbuild_start observer_thread generation_clock final_path_start
IMPORTS := KERNEL32.dll:CloseHandle KERNEL32.dll:CreateDirectoryW KERNEL32.dll:CreateFileW \
	KERNEL32.dll:CreateProcessW KERNEL32.dll:CreateThread KERNEL32.dll:DeleteFileW \
	KERNEL32.dll:DeleteProcThreadAttributeList KERNEL32.dll:ExitProcess KERNEL32.dll:FindClose \
	KERNEL32.dll:FindFirstFileW KERNEL32.dll:FindNextFileW KERNEL32.dll:FlushFileBuffers \
	KERNEL32.dll:GetCommandLineW KERNEL32.dll:GetCurrentDirectoryW KERNEL32.dll:GetCurrentProcessId \
	KERNEL32.dll:GetExitCodeProcess KERNEL32.dll:GetFileAttributesW KERNEL32.dll:GetFileInformationByHandle \
	KERNEL32.dll:GetFinalPathNameByHandleW KERNEL32.dll:GetFullPathNameW KERNEL32.dll:GetLastError \
	KERNEL32.dll:GetStdHandle KERNEL32.dll:GetTickCount64 KERNEL32.dll:InitializeProcThreadAttributeList \
	KERNEL32.dll:MoveFileExW KERNEL32.dll:OpenProcess KERNEL32.dll:ReadFile \
	KERNEL32.dll:RemoveDirectoryW KERNEL32.dll:SetFilePointer KERNEL32.dll:SetHandleInformation \
	KERNEL32.dll:SetLastError KERNEL32.dll:Sleep KERNEL32.dll:TerminateProcess \
	KERNEL32.dll:UpdateProcThreadAttribute KERNEL32.dll:VirtualAlloc KERNEL32.dll:VirtualFree \
	KERNEL32.dll:WaitForSingleObject KERNEL32.dll:WriteFile NTDLL.dll:NtCreateFile \
	NTDLL.dll:NtQueryDirectoryFile NTDLL.dll:NtSetInformationFile
LINK := -m i386pe --text-address 0x00401000 $(foreach i,$(IMPORTS),--import __imp_$(lastword $(subst :, ,$(i)))=$(i))
else
HOST_STARTUP := start
LINK := -m elf_i386 --text-address 0x08048000
endif
OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(HOST_STARTUP) $(CORE) blocks))
# Only these two host objects use the block routines. SDK and
# fixed-point builds still compile the portable runtime and SHA implementation.
$(OUT)/runtime.o $(OUT)/cupidbuild_host.o: FLAGS += -D CUPID_BOOTSTRAP_BLOCKS=1
$(OUT)/blocks.o: bootstrap/host/blocks.asm
	$(BUILD) assemble-cupidasm-object $(CHECK) --source $< --output $@
ifneq ($(TARGET_OS),)
ifneq ($(TARGET),i386-$(TARGET_OS))
$(error Run the $(TARGET_OS) bootstrap on its matching host)
endif
endif

# DrvFS cannot install the directory with the Linux no-replace rename.
# Build the current PE manifest reader with the checked Windows tools.
# Compilation of the SDK itself stays in WSL.
ifeq ($(TARGET),i386-linux)
ifneq ($(wildcard /usr/bin/wslpath),)
WINDOWS_ROOT := $(shell /usr/bin/wslpath -m "$(ROOT)")
endif
endif

CUPID_SDK_JOBS ?= 2
.PHONY: verify bootstrap sdk install-sdk
ifneq ($(findstring :/,$(WINDOWS_ROOT)),)
.PHONY: windows-publisher
windows-publisher:
	MAKEFLAGS= make.exe -f bootstrap/host/Makefile publisher OS=Windows_NT
WINDOWS_PUBLISH := build/host-i386-windows/cupidbuild.exe publish-sdk \
	--root "$(WINDOWS_ROOT)" --output "$(OUTPUT)" \
	--candidate "$(dir $(OUTPUT)).cupidc-contracts-build-$$id/publication" \
	--backup "$(dir $(OUTPUT)).cupidc-contracts.backup-$$id" \
	--seed-release bootstrap/seeds/release.json --retire-backup
sdk: $(DRIVER) windows-publisher
	id=$$$$; $(DRIVER) stage-sdk "$(ROOT)" "$(OUTPUT)" "$$id" "$(CUPID_SDK_JOBS)" && $(WINDOWS_PUBLISH)

# Retry a completed candidate after an interrupted Windows publication.
install-sdk: verify windows-publisher
	id="$(SDK_STAGE_ID)"; case "$$id" in ""|*[!0-9]*) exit 2;; esac; $(WINDOWS_PUBLISH)
else
sdk: $(DRIVER)
	$(DRIVER) sdk "$(ROOT)" "$(OUTPUT)" "$(CUPID_SDK_JOBS)"
install-sdk:
	$(error install-sdk requires a Windows drive in WSL)
endif

verify: $(DRIVER)
	$(DRIVER) verify "$(ROOT)"
ifeq ($(OS),Windows_NT)
bootstrap: publisher
endif
bootstrap: $(DRIVER)
	$(DRIVER) bootstrap "$(ROOT)" "$(OUTPUT)" $(if $(CUPID_BOOTSTRAP_JOBS),"$(CUPID_BOOTSTRAP_JOBS)")

$(OUT):
ifeq ($(OS),Windows_NT)
	if not exist "$(subst /,\,$@)\." mkdir "$(subst /,\,$@)"
else
	test ! -L build && test ! -L "$@" && mkdir -p "$@"
endif

$(OBJECTS): bootstrap/host/Makefile $(INPUTS) | $(OUT)
$(addprefix $(OUT)/,$(addsuffix .o,$(CORE))): $(HEADERS)
$(OUT)/cupidbuild_host.o: $(wildcard toolchain/cupidbuild_host*.inc)
$(OUT)/observed_file.o: toolchain/cupidbuild/observed_file.cc toolchain/cupidbuild/observed_file.h
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(OUT)/object_receipt.o: toolchain/cupidbuild/object_receipt.cc toolchain/cupidbuild/object_receipt.h toolchain/cupidbuild/observed_file.h $(wildcard toolchain/cupidbuild_compile_inputs.inc toolchain/cupidbuild/cupidbuild_compile_inputs.inc)
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(OUT)/driver.o: toolchain/cupidbuild/observed_file.h toolchain/cupidbuild/object_receipt.h
$(OUT)/driver.o: bootstrap/host/driver.cc $(wildcard bootstrap/host/*.inc)
	$(COMPILE) $(FLAGS) -c /bootstrap/host/driver.cc -o /$@
$(OUT)/%.o: toolchain/%.cc
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(OUT)/%.o: $(HOST)/%.cc
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(addprefix $(OUT)/,$(addsuffix .o,$(HOST_STARTUP))): $(OUT)/%.o: $(HOST)/%.asm
	$(BUILD) assemble-cupidasm-object $(CHECK) --source $< --output $@
$(DRIVER): $(OBJECTS)
	$(RUN) --tool cupidld -- $(LINK) --entry _start -o $@ $(OBJECTS)

# Keep source staging out of the seed's SDK generation and link order.
LAYOUT := $(OUT)/source-layout.$(EXT)
$(OUT)/layout.o: bootstrap/host/layout.cc bootstrap/host/Makefile $(INPUTS) $(HEADERS) | $(OUT)
	$(COMPILE) $(FLAGS) -c /$< -o /$@
$(LAYOUT): $(OUT)/layout.o $(filter-out $(OUT)/driver.o $(OUT)/object_receipt.o,$(OBJECTS))
	$(RUN) --tool cupidld -- $(LINK) --entry _start -o $@ $^
.PHONY: layout
layout: $(LAYOUT)
	$(LAYOUT) "$(ROOT)"

.PHONY: driver
driver: $(DRIVER)

# Build a local coordinator in the staged tree. The seed still compiles,
# assembles and links this program and supplies every tool it invokes.
PUBLISHER := $(OUT)/cupidbuild.$(EXT)
PUBLISHER_CORE := cupidbuild_main cupidbuild ctool_host ctool elf32 \
	cupidbuild_artifacts artifact_size_policy user_syscall_abi cupidbuild_user_abi \
	iso_fixture_bundle cupidbuild_iso cupidbuild_iso_capture cupidbuild_iso_image \
	cupidbuild_iso_publication fat16_stage fat16_names disk_image cupidbuild_source_path \
	cupidbuild_source_file cupidbuild_source_stage cupidbuild_disk_integer \
	cupidbuild_disk_options cupidbuild_disk_input_discovery cupidbuild_sdk_manifest
PUBLISHER_OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o,$(PUBLISHER_CORE)))
$(PUBLISHER_OBJECTS): bootstrap/host/Makefile $(INPUTS) $(HEADERS) | $(OUT)
$(OUT)/cupidbuild.o: $(wildcard toolchain/cupidbuild*.inc)
$(OUT)/fat16_names.o: toolchain/fat16_name_profiles.inc
$(OUT)/cupidbuild_disk_integer.o: toolchain/cupidbuild_disk_integer_tables.inc
$(OUT)/cupidbuild_main.o: FLAGS := -D CUPID_TOOLCHAIN_MANIFEST_LIVE=1
ifeq ($(OS),Windows_NT)
$(OUT)/ctool_host.o: FLAGS := -D _WIN32=1
$(OUT)/cupidbuild.o: FLAGS := -D _WIN32=1 -D CUPIDBUILD_WINDOWS_GENERATION=1
endif
$(OUT)/cupidbuild_sdk_manifest.o: toolchain/tests/toolchain_manifest_contract.cc
	$(COMPILE) -D CUPID_TOOLCHAIN_MANIFEST_LIVE=1 -D CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1 -c /$< -o /$@
$(PUBLISHER): $(filter-out $(OUT)/driver.o $(OUT)/object_receipt.o $(OUT)/observed_file.o,$(OBJECTS)) $(PUBLISHER_OBJECTS)
	$(RUN) --tool cupidld -- $(LINK) --entry _start -o $@ $^

.PHONY: publisher
publisher: $(PUBLISHER)
endif
