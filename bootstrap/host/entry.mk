# The release seeds identify inputs by their original paths. Run the same
# recipes in a private directory with those names, once per Make invocation.
.DEFAULT_GOAL := $(ENTRY_DEFAULT)
REQUESTED := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),$(ENTRY_DEFAULT))
VIEW := $(ENTRY_ROOT)/build/seed
# Let an explicit -j (including -j1) or an inherited jobserver win. Expand
# at recipe time, when GNU Make has finished setting its parallel flags.
CUPID_JOBS ?= 8
entry-jobs = $(if $(filter -j% --jobserver%,$(MAKEFLAGS)),,-j$(or $(CUPID_JOBS),8))
ifneq ($(word 2,$(MAKECMDGOALS)),)
# Preserve command-line ordering for combinations such as clean all.
entry-jobs :=
endif
ifeq ($(ENTRY_ROOT),.)
ifeq ($(ENTRY_ARGS),)
# Keep the checked release in build/seed. The normal checkout image also
# needs the guest worker and a writable copy of the source tree.
ifeq ($(strip $(PRODUCTION_SEED_MANIFEST) $(PRODUCTION_SEED_RELEASE) \
    $(BOOTSTRAP_SEED_MANIFEST) $(BOOTSTRAP_WINDOWS_SEED_MANIFEST) \
    $(KERNEL) $(BOOTLOADER) $(OS_IMAGE) $(HDD_MB) $(FAT_START_LBA) $(ARTIFACT_SIZE_POLICY)),)
BOOT_GOALS := all incremental cupidos.img headless-image headless-net-image
BOOT_ACTIONS := $(filter run run-% sync-% stage-wads,$(REQUESTED))
ifneq ($(filter $(BOOT_GOALS) $(BOOT_ACTIONS),$(REQUESTED)),)
EDITABLE_IMAGE := ../../cupidos.img
WAD_SRCS ?= $(sort $(wildcard /usr/share/games/doom/freedoom*.wad))
ifneq ($(strip $(WAD_SRCS)),)
SEED_OPTIONS := "WAD_SRCS=$(abspath $(WAD_SRCS))"
endif
REQUESTED := $(filter-out $(BOOT_ACTIONS),$(REQUESTED))
ifeq ($(filter $(BOOT_GOALS),$(REQUESTED)),)
REQUESTED += all
endif
# Dry runs cannot create a missing receipt checker.
ifeq ($(findstring n,$(firstword -$(MAKEFLAGS))),)
ifeq ($(MAKECMDGOALS),)
REQUESTED := incremental
else ifeq ($(words $(MAKECMDGOALS)),1)
ifneq ($(filter run run-% headless-image headless-net-image cupidos.img,$(MAKECMDGOALS)),)
REQUESTED := incremental
endif
endif
endif
endif
endif
endif
endif
FORWARDED := $(filter-out seed-tree,$(REQUESTED))
# The checked seeds still bind each output to its bundle source. Translate
# individual checkout object requests and copy only those results back.
empty :=
space := $(empty) $(empty)
ifeq ($(ENTRY_ROOT),.)
ifneq ($(filter %.o,$(FORWARDED)),)
source-pairs := $(subst $(space),:,$(file <bootstrap/host/source-paths.txt))
object-pairs := $(patsubst %.cc,%.o,$(subst .cc:,.o:,$(filter %.cc,$(source-pairs))))
object-pairs += $(foreach p,kernel/cpu/ksyms_data.o kernel/util/bin_programs_gen.o kernel/util/demos_programs_gen.o kernel/util/docs_programs_gen.o,$(p):src/$(p))
endif
endif
seed-object = $(firstword $(subst :, ,$(filter %:$(1),$(object-pairs))))
seed-target = $(or $(call seed-object,$(1)),$(1))
SEED_GOALS := $(foreach goal,$(FORWARDED),$(call seed-target,$(goal)))
EXPORT_OBJECTS := $(foreach goal,$(filter %.o,$(FORWARDED)),$(if $(call seed-object,$(goal)),$(goal)))

ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif

.PHONY: seed-tree forward $(FORWARDED) $(MAKECMDGOALS) $(ENTRY_DEFAULT)
seed-tree:
	+$(MAKE) --no-print-directory $(entry-jobs) -C $(ENTRY_ROOT) -f bootstrap/host/Makefile layout

ifneq ($(FORWARDED),)
$(filter-out seed-tree,$(if $(MAKECMDGOALS),$(MAKECMDGOALS),$(ENTRY_DEFAULT))): forward
ifneq ($(strip $(EXPORT_OBJECTS)),)
$(EXPORT_OBJECTS):
	$(call export-file,$(call seed-object,$@),$@)
endif
forward: seed-tree
	+$(MAKE) --no-print-directory $(entry-jobs) -C $(VIEW) $(ENTRY_ARGS) $(SEED_OPTIONS) $(SEED_GOALS)
ifeq ($(ENTRY_ROOT),.)
ifneq ($(filter clean distclean,$(FORWARDED)),)
	$(PYTHON) tools/hostbuild.py clean boot/boot.bin "src/kernel/**/*.o" "src/drivers/**/*.o"
endif
ifneq ($(filter clean-image distclean,$(FORWARDED)),)
	$(PYTHON) tools/hostbuild.py clean cupidos.img
endif
ifneq ($(filter bootstrap-audit,$(FORWARDED)),)
	$(call export-file,docs/bootstrap/audits/active-build.json)
	$(call export-file,docs/bootstrap/ACTIVE-SOURCE-AUDIT.md)
	$(call export-file,toolchain/tests/cupidc_pp_active_cases.inc)
endif
ifneq ($(EDITABLE_IMAGE),)
	+$(MAKE) --no-print-directory $(entry-jobs) -C $(VIEW)/bootstrap/guest guest-build
	$(PYTHON) bootstrap/guest/boot_image.py --wads $(WAD_SRCS)
ifneq ($(BOOT_ACTIONS),)
	+$(MAKE) --no-print-directory $(entry-jobs) -C $(VIEW) OS_IMAGE=$(EDITABLE_IMAGE) -o $(EDITABLE_IMAGE) $(BOOT_ACTIONS)
endif
else
ifeq ($(or $(OS_IMAGE),cupidos.img),cupidos.img)
ifneq ($(filter all incremental cupidos.img run run-log run-headless sync-% stage-wads,$(FORWARDED)),)
	$(call export-file,cupidos.img)
endif
endif
endif
ifneq ($(filter all incremental cupidos.img boot/boot.bin,$(FORWARDED)),)
	$(call export-file,boot/boot.bin)
endif
endif
endif

ifeq ($(OS),Windows_NT)
export-file = copy /B /Y "$(subst /,\,$(VIEW)/$(1))" "$(subst /,\,$(or $(2),$(1)))" >NUL
else
export-file = cp -p "$(VIEW)/$(1)" "$(or $(2),$(1))"
endif
