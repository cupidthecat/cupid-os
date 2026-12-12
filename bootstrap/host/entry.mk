# The release seeds identify inputs by their original paths. Run the same
# recipes in a private directory with those names, once per Make invocation.
.DEFAULT_GOAL := $(ENTRY_DEFAULT)
REQUESTED := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),$(ENTRY_DEFAULT))
VIEW := $(ENTRY_ROOT)/build/seed
FORWARDED := $(filter-out seed-tree,$(REQUESTED))

ifeq ($(OS),Windows_NT)
PYTHON ?= python
else
PYTHON ?= python3
endif

.PHONY: seed-tree forward $(FORWARDED)
seed-tree:
	+$(MAKE) --no-print-directory -C $(ENTRY_ROOT) -f bootstrap/host/Makefile layout

ifneq ($(FORWARDED),)
$(FORWARDED): forward ;
forward: seed-tree
	+$(MAKE) --no-print-directory -C $(VIEW) $(ENTRY_ARGS) $(FORWARDED)
ifeq ($(ENTRY_ROOT),.)
ifneq ($(filter clean distclean,$(FORWARDED)),)
	$(PYTHON) tools/hostbuild.py clean boot/boot.bin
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
export-file = copy /B /Y "$(subst /,\,$(VIEW)/$(1))" "$(subst /,\,$(1))" >NUL
else
export-file = cp -p "$(VIEW)/$(1)" "$(1)"
endif
