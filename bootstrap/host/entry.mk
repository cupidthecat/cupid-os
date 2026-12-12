# The release seeds identify inputs by their original paths. Run the same
# recipes in a private directory with those names, once per Make invocation.
.DEFAULT_GOAL := $(ENTRY_DEFAULT)
REQUESTED := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),$(ENTRY_DEFAULT))
VIEW := $(ENTRY_ROOT)/build/seed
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

.PHONY: seed-tree forward $(FORWARDED)
seed-tree:
	+$(MAKE) --no-print-directory -C $(ENTRY_ROOT) -f bootstrap/host/Makefile layout

ifneq ($(FORWARDED),)
$(FORWARDED): forward
ifneq ($(strip $(EXPORT_OBJECTS)),)
$(EXPORT_OBJECTS):
	$(call export-file,$(call seed-object,$@),$@)
endif
forward: seed-tree
	+$(MAKE) --no-print-directory -C $(VIEW) $(ENTRY_ARGS) $(SEED_GOALS)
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
ifneq ($(filter all incremental cupidos.img run run-log run-headless sync-% stage-wads,$(FORWARDED)),)
	$(call export-file,cupidos.img)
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
