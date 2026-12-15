## @file
#  @brief Record build ownership, input closures, and language requirements.
"""Produce a deterministic inventory of Cupid OS build and language inputs."""

from __future__ import annotations

import argparse
import ast
import functools
import collections
import hashlib
import json
import os
import posixpath
import re
import shlex
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

if __name__ in {"__main__", "__mp_main__"} and not __package__:
    import build_graph_ast as python_ast
    import build_graph_behavior as behavior
    import build_graph_features as source_features
    import build_graph_fixed_point as fixed_point
    import build_graph_kernel_inputs as kernel_inputs
    import build_graph_make as make_rules
    import build_graph_pe32 as pe32
    import build_graph_profile as profile_manifest
    import build_graph_preprocessor as preprocessing
    import build_graph_publication as publication
    import build_graph_report as report
    import build_graph_seed_runner as seed_runner
    import build_graph_windows as windows_behavior
else:
    from tools import build_graph_ast as python_ast
    from tools import build_graph_behavior as behavior
    from tools import build_graph_features as source_features
    from tools import build_graph_fixed_point as fixed_point
    from tools import build_graph_kernel_inputs as kernel_inputs
    from tools import build_graph_make as make_rules
    from tools import build_graph_pe32 as pe32
    from tools import build_graph_profile as profile_manifest
    from tools import build_graph_preprocessor as preprocessing
    from tools import build_graph_publication as publication
    from tools import build_graph_report as report
    from tools import build_graph_seed_runner as seed_runner
    from tools import build_graph_windows as windows_behavior

MakeRule = make_rules.MakeRule
_parse_make_rules = make_rules.parse_make_rules
_reachable_rules = make_rules.reachable_rules
_recipe_tokens = make_rules.recipe_tokens
LINUX_BOOTSTRAP_SEED_INPUTS = make_rules.LINUX_BOOTSTRAP_SEED_INPUTS
WINDOWS_PRODUCTION_SEED_INPUTS = make_rules.WINDOWS_PRODUCTION_SEED_INPUTS
AuditError = source_features.AuditError
_language = source_features.source_language
_source_digest = source_features.source_digest


SCHEMA = "cupid.build-graph-audit.v1"
SOURCE_SUFFIX_OWNERSHIP_POLICY = (
    "bootstrap/audits/c-source-suffix-ownership.json"
)
SOURCE_SUFFIX_OWNERSHIP_SCHEMA = "cupid.c-source-suffix-ownership.v1"
BROWSER_FRAGMENT_COUNT = 26
# Keep the checked graph independent of the host running the audit. The
# Windows branch stays canonical so platform-specific declarations remain
# visible, while the C locale keeps Make wildcard ordering stable. Direct
# Linux builds cover the Linux execution branch.
# The canonical graph excludes host-local, optional WAD assets.
CANONICAL_MAKE_VARIABLES = ("OS=Windows_NT", "WAD_SRCS=")
ARTIFACT_SIZE_CONTRACT_TRANSFORM_INPUTS = frozenset(
    {
        "Makefile",
        "bootstrap/seeds/release.json",
        "boot/boot.bin",
        "kernel/kernel.bin",
        "kernel/kernel.elf",
        "kernel/kernel.elf.pass1",
        "bootstrap/artifact-size-policy.json",
        *LINUX_BOOTSTRAP_SEED_INPUTS,
        *WINDOWS_PRODUCTION_SEED_INPUTS,
    }
)
ARTIFACT_SIZE_CONTRACT_RECIPE = [
    "$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX) verify-artifact-sizes \\",
    "--root \"$(CURDIR)\" --policy $(ARTIFACT_SIZE_POLICY) \\",
    "--seed-manifest $(BOOTSTRAP_SEED_MANIFEST) \\",
    "--checked-manifest $(BOOTSTRAP_WINDOWS_SEED_MANIFEST) \\",
    "--execution-manifest $(PRODUCTION_SEED_MANIFEST)",
]
TOOLCHAIN_MANIFEST_CONTRACT_BUILD_INPUTS = (
    "toolchain/Makefile",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-linux/runtime.cc",
    "toolchain/hosted/i386-linux/start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/tests/toolchain_manifest_contract.cc",
    "tools/artifact_size_policy.py",
    "tools/bootstrap_toolchain.py",
    "tools/cupidc_toolchain_contracts.py",
    "tools/toolchain_manifest_contract.py",
)
TOOLCHAIN_MANIFEST_CONTRACT_ARTIFACT_INPUTS = (
    "toolchain/build/cupidc-contracts/core-contract.elf",
    "toolchain/build/cupidc-contracts/user-syscall-abi-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-pp-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-type-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-frontend-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-ir-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-object-contract.elf",
    "toolchain/build/cupidc-contracts/elf32-contract.elf",
    "toolchain/build/cupidc-contracts/x86-contract.elf",
    "toolchain/build/cupidc-contracts/cupiddis-contract.elf",
    "toolchain/build/cupidc-contracts/cupidasm-contract.elf",
    "toolchain/build/cupidc-contracts/cupidasm-demos-contract.elf",
    "toolchain/build/cupidc-contracts/cupidasm-kernel-elf-contract.elf",
    "toolchain/build/cupidc-contracts/cupidobj-contract.elf",
    "toolchain/build/cupidc-contracts/cupidld-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-runtime-contract.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupidasm.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupiddis.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupidld.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupidobj.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupidc.elf",
    "toolchain/build/cupidc-contracts/cupidc-cupidbuild.elf",
)
CUPIDC_OBJECT_TEST_INPUTS = (
    "toolchain/tests/cupidc_object/aggregates.cc",
    "toolchain/tests/cupidc_object/attributes.cc",
    "toolchain/tests/cupidc_object/automatic.cc",
    "toolchain/tests/cupidc_object/bit_fields.cc",
    "toolchain/tests/cupidc_object/bridges.cc",
    "toolchain/tests/cupidc_object/contract.h",
    "toolchain/tests/cupidc_object/control.cc",
    "toolchain/tests/cupidc_object/conversions.cc",
    "toolchain/tests/cupidc_object/declarations.cc",
    "toolchain/tests/cupidc_object/descriptors.cc",
    "toolchain/tests/cupidc_object/entry.cc",
    "toolchain/tests/cupidc_object/execution.cc",
    "toolchain/tests/cupidc_object/extended.cc",
    "toolchain/tests/cupidc_object/file_fabs.cc",
    "toolchain/tests/cupidc_object/file_math.cc",
    "toolchain/tests/cupidc_object/floating.h",
    "toolchain/tests/cupidc_object/floating_math.cc",
    "toolchain/tests/cupidc_object/hosted.cc",
    "toolchain/tests/cupidc_object/inline_asm.cc",
    "toolchain/tests/cupidc_object/integer.cc",
    "toolchain/tests/cupidc_object/literals.cc",
    "toolchain/tests/cupidc_object/machine.h",
    "toolchain/tests/cupidc_object/modes.h",
    "toolchain/tests/cupidc_object/narrow.cc",
    "toolchain/tests/cupidc_object/pointers.cc",
    "toolchain/tests/cupidc_object/ports.cc",
    "toolchain/tests/cupidc_object/powers.cc",
    "toolchain/tests/cupidc_object/returns.cc",
    "toolchain/tests/cupidc_object/scalars.cc",
    "toolchain/tests/cupidc_object/simd.cc",
    "toolchain/tests/cupidc_object/static_checks.cc",
    "toolchain/tests/cupidc_object/static_data.cc",
    "toolchain/tests/cupidc_object/support.cc",
    "toolchain/tests/cupidc_object/symbolic.h",
    "toolchain/tests/cupidc_object/transcendentals.cc",
    "toolchain/tests/cupidc_object/transport.cc",
    "toolchain/tests/cupidc_object/validation.h",
    "toolchain/tests/cupidc_object/wide_calls.cc",
    "toolchain/tests/cupidc_object/wide_ops.cc",
    "toolchain/tests/cupidc_object/wide_values.cc",
)
TOOLCHAIN_MANIFEST_PUBLICATION_INPUTS = (
    "kernel/core/syscall.cc",
    "kernel/core/syscall.h",
    "kernel/core/types.h",
    "kernel/fs/vfs.h",
    "kernel/lang/as_elf.cc",
    "kernel/lang/as_elf.h",
    "kernel/network/socket.h",
    "toolchain/Makefile",
    "toolchain/artifact_size_policy.h",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/ctool.h",
    "toolchain/ctool_host.h",
    "toolchain/cupidasm.h",
    "toolchain/cupidasm_internal.h",
    "toolchain/cupidbuild.h",
    "toolchain/cupidbuild_artifacts.h",
    "toolchain/cupidbuild_disk_input_discovery.h",
    "toolchain/cupidbuild_disk_integer.h",
    "toolchain/cupidbuild_disk_options.h",
    "toolchain/cupidbuild_host.h",
    "toolchain/cupidbuild_iso.h",
    "toolchain/cupidbuild_iso_capture.h",
    "toolchain/cupidbuild_iso_image.h",
    "toolchain/cupidbuild_iso_publication.h",
    "toolchain/cupidbuild_jpeg.h",
    "toolchain/cupidbuild_source_file.h",
    "toolchain/cupidbuild_source_path.h",
    "toolchain/cupidbuild_source_stage.h",
    "toolchain/cupidbuild_user_abi.h",
    "toolchain/cupidc_emit.h",
    "toolchain/cupidc_emit_internal.h",
    "toolchain/cupidc_frontend.h",
    "toolchain/cupidc_frontend_internal.h",
    "toolchain/cupidc_ir.h",
    "toolchain/cupidc_ir_internal.h",
    "toolchain/cupidc_pp.h",
    "toolchain/cupidc_pp_internal.h",
    "toolchain/cupidc_type.h",
    "toolchain/cupiddis.h",
    "toolchain/cupiddis_internal.h",
    "toolchain/cupidld.h",
    "toolchain/cupidobj.h",
    "toolchain/disk_image.h",
    "toolchain/elf32.h",
    "toolchain/fat16_names.h",
    "toolchain/fat16_stage.h",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-windows/cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/generation_clock.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
    "toolchain/hosted/i386-windows/publication_runtime.cc",
    "toolchain/hosted/i386-windows/publication_start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/start.asm",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/utf8_long_path_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/windows_utf8.cc",
    "toolchain/hosted/sdk_stage_link.cc",
    "toolchain/iso_fixture_bundle.h",
    "toolchain/native_utf8.h",
    "toolchain/path_encoding.cc",
    "toolchain/path_encoding.h",
    "toolchain/pe32.h",
    "toolchain/pe32_impl.h",
    "toolchain/seed_manifest.h",
    "toolchain/seed_release.h",
    "toolchain/tests/core_contract.cc",
    "toolchain/tests/cupidasm_contract.cc",
    "toolchain/tests/cupidasm_demos_contract.cc",
    "toolchain/tests/cupidasm_kernel_elf_contract.cc",
    "toolchain/tests/cupidasm_publication_contract.inc",
    "toolchain/tests/cupidasm_source_contract.inc",
    "toolchain/tests/cupidc_exact_floating_literal_fixture.h",
    "toolchain/tests/cupidc_frontend_contract.cc",
    "toolchain/tests/cupidc_ir_contract.cc",
    "toolchain/tests/cupidc_kernel_simd_fixture.h",
    "toolchain/tests/cupidc_layout_stress_contract.inc",
    *CUPIDC_OBJECT_TEST_INPUTS,
    "toolchain/tests/cupidc_object_contract.cc",
    "toolchain/tests/cupidc_pp_active_cases.inc",
    "toolchain/tests/cupidc_pp_conditional_cases.inc",
    "toolchain/tests/cupidc_pp_contract.cc",
    "toolchain/tests/cupidc_pp_directive_contract.inc",
    "toolchain/tests/cupidc_pp_include_contract.inc",
    "toolchain/tests/cupidc_pp_macro_contract.inc",
    "toolchain/tests/cupidc_pp_source_contract.inc",
    "toolchain/tests/cupidc_source_spelling_fixture.h",
    "toolchain/tests/cupidc_static_long_double_arithmetic_fixture.h",
    "toolchain/tests/cupidc_static_long_double_control_fixture.h",
    "toolchain/tests/cupidc_static_long_double_integer_fixture.h",
    "toolchain/tests/cupidc_type_contract.cc",
    "toolchain/tests/cupiddis/contract.h",
    "toolchain/tests/cupiddis/images_contract.cc",
    "toolchain/tests/cupiddis/raw_contract.cc",
    "toolchain/tests/cupiddis_contract.cc",
    "toolchain/tests/cupidld_contract.cc",
    "toolchain/tests/cupidld_pe32_cases.inc",
    "toolchain/tests/cupidobj_contract.cc",
    "toolchain/tests/cupidobj_image_contract.inc",
    "toolchain/tests/elf32_contract.cc",
    "toolchain/tests/hosted_i386_runtime_contract.cc",
    "toolchain/tests/hosted_i386_windows_contract.cc",
    "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    "toolchain/tests/toolchain_manifest_contract.cc",
    "toolchain/tests/user_syscall_abi_contract.cc",
    "toolchain/tests/x86_active_cases.inc",
    "toolchain/tests/x86_catalogue_contract.inc",
    "toolchain/tests/x86_contract.cc",
    "toolchain/tests/x86_inline_cases.inc",
    "toolchain/tests/x86_integer_contract.inc",
    "toolchain/tests/x86_operand_contract.inc",
    "toolchain/user_syscall_abi.h",
    "toolchain/x86.cc",
    "toolchain/x86.h",
    "toolchain/x86_internal.h",
    "tools/__init__.py",
    "tools/bootstrap_stage_release.py",
    "tools/bootstrap_toolchain.py",
    "tools/bootstrap_user_abi.py",
    "tools/cupidc_toolchain_contracts.py",
    "tools/seed_release_identity.py",
    "tools/user_syscall_abi.py",
    "user/cupid.h",
)
TOOLCHAIN_MANIFEST_BOOTSTRAP_INPUTS = (
    "link.ld",
    "toolchain/artifact_size_policy.cc",
    "toolchain/artifact_size_policy.h",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/ctool.cc",
    "toolchain/ctool.h",
    "toolchain/ctool_host.cc",
    "toolchain/ctool_host.h",
    "toolchain/cupidasm.cc",
    "toolchain/cupidasm_elf.cc",
    "toolchain/cupidasm_expr.cc",
    "toolchain/cupidasm_layout.cc",
    "toolchain/cupidasm_lex.cc",
    "toolchain/cupidasm_parse.cc",
    "toolchain/cupidasm_raw.cc",
    "toolchain/cupidasm.h",
    "toolchain/cupidasm_internal.h",
    "toolchain/cupidasm_main.cc",
    "toolchain/cupidbuild.cc",
    "toolchain/cupidbuild.h",
    "toolchain/cupidbuild_artifacts.cc",
    "toolchain/cupidbuild_artifacts.h",
    "toolchain/cupidbuild_compile_inputs.inc",
    "toolchain/cupidbuild_compile_profile.inc",
    "toolchain/cupidbuild_disk_image.inc",
    "toolchain/cupidbuild_disk_input_discovery.cc",
    "toolchain/cupidbuild_disk_input_discovery.h",
    "toolchain/cupidbuild_disk_integer.cc",
    "toolchain/cupidbuild_disk_integer.h",
    "toolchain/cupidbuild_disk_integer_tables.inc",
    "toolchain/cupidbuild_disk_options.cc",
    "toolchain/cupidbuild_disk_options.h",
    "toolchain/cupidbuild_host.cc",
    "toolchain/cupidbuild_host.h",
    "toolchain/cupidbuild_host_candidate_store.inc",
    "toolchain/cupidbuild_host_external_inputs.inc",
    "toolchain/cupidbuild_host_frozen_inputs.inc",
    "toolchain/cupidbuild_host_source_paths.inc",
    "toolchain/cupidbuild_host_checked_process.inc",
    "toolchain/cupidbuild_host_input_snapshots.inc",
    "toolchain/cupidbuild_host_linux.inc",
    "toolchain/cupidbuild_host_observer.inc",
    "toolchain/cupidbuild_host_observer_binding.inc",
    "toolchain/cupidbuild_host_observer_inventory.inc",
    "toolchain/cupidbuild_host_observer_workers.inc",
    "toolchain/cupidbuild_host_posix.inc",
    "toolchain/cupidbuild_host_private_workspace.inc",
    "toolchain/cupidbuild_host_profile_parent.inc",
    "toolchain/cupidbuild_host_publication.inc",
    "toolchain/cupidbuild_host_publication_lock.inc",
    "toolchain/cupidbuild_host_transaction_lifetime.inc",
    "toolchain/cupidbuild_host_windows.inc",
    "toolchain/cupidbuild_iso.cc",
    "toolchain/cupidbuild_iso.h",
    "toolchain/cupidbuild_iso_capture.cc",
    "toolchain/cupidbuild_iso_capture.h",
    "toolchain/cupidbuild_iso_image.cc",
    "toolchain/cupidbuild_iso_image.h",
    "toolchain/cupidbuild_iso_publication.cc",
    "toolchain/cupidbuild_iso_publication.h",
    "toolchain/cupidbuild_jpeg.h",
    "toolchain/cupidbuild_kernel_image.inc",
    "toolchain/cupidbuild_main.cc",
    "toolchain/cupidbuild_sdk_generation_windows.inc",
    "toolchain/cupidbuild_source_file.cc",
    "toolchain/cupidbuild_source_file.h",
    "toolchain/cupidbuild_source_path.cc",
    "toolchain/cupidbuild_source_path.h",
    "toolchain/cupidbuild_source_stage.cc",
    "toolchain/cupidbuild_source_stage.h",
    "toolchain/cupidbuild_user_abi.cc",
    "toolchain/cupidbuild_user_abi.h",
    "toolchain/cupidbuild_validation.inc",
    "toolchain/cupidc_emit.cc",
    "toolchain/cupidc_emit_asm.cc",
    "toolchain/cupidc_emit_asm_registers.cc",
    "toolchain/cupidc_emit_asm_x87.cc",
    "toolchain/cupidc_emit_calls.cc",
    "toolchain/cupidc_emit_data.cc",
    "toolchain/cupidc_emit_file_assembly.cc",
    "toolchain/cupidc_emit_float.cc",
    "toolchain/cupidc_emit_functions.cc",
    "toolchain/cupidc_emit_instructions.cc",
    "toolchain/cupidc_emit_types.cc",
    "toolchain/cupidc_emit_wide.cc",
    "toolchain/cupidc_emit_x86.cc",
    "toolchain/cupidc_emit.h",
    "toolchain/cupidc_emit_internal.h",
    "toolchain/cupidc_frontend.cc",
    "toolchain/cupidc_frontend_addresses.cc",
    "toolchain/cupidc_frontend_assembly_operands.cc",
    "toolchain/cupidc_frontend_assembly_validation.cc",
    "toolchain/cupidc_frontend_attributes.cc",
    "toolchain/cupidc_frontend_bindings.cc",
    "toolchain/cupidc_frontend_composite.cc",
    "toolchain/cupidc_frontend_constant_expression.cc",
    "toolchain/cupidc_frontend_conversions.cc",
    "toolchain/cupidc_frontend_declarations.cc",
    "toolchain/cupidc_frontend_declarators.cc",
    "toolchain/cupidc_frontend_definitions.cc",
    "toolchain/cupidc_frontend_floating_constants.cc",
    "toolchain/cupidc_frontend_initializers.cc",
    "toolchain/cupidc_frontend_layout_queries.cc",
    "toolchain/cupidc_frontend_literals.cc",
    "toolchain/cupidc_frontend_operators.cc",
    "toolchain/cupidc_frontend_postfix.cc",
    "toolchain/cupidc_frontend_publish.cc",
    "toolchain/cupidc_frontend_statements.cc",
    "toolchain/cupidc_frontend_static_values.cc",
    "toolchain/cupidc_frontend_syntax_nodes.cc",
    "toolchain/cupidc_frontend_types.cc",
    "toolchain/cupidc_frontend.h",
    "toolchain/cupidc_frontend_internal.h",
    "toolchain/cupidc_ir.cc",
    "toolchain/cupidc_ir_arithmetic.cc",
    "toolchain/cupidc_ir_assembly.cc",
    "toolchain/cupidc_ir_control.cc",
    "toolchain/cupidc_ir_expressions.cc",
    "toolchain/cupidc_ir_functions.cc",
    "toolchain/cupidc_ir_initializers.cc",
    "toolchain/cupidc_ir_stack.cc",
    "toolchain/cupidc_ir_stores.cc",
    "toolchain/cupidc_ir_types.cc",
    "toolchain/cupidc_ir.h",
    "toolchain/cupidc_ir_internal.h",
    "toolchain/cupidc_main.cc",
    "toolchain/cupidc_pp.cc",
    "toolchain/cupidc_pp_condition.cc",
    "toolchain/cupidc_pp_directives.cc",
    "toolchain/cupidc_pp_expand.cc",
    "toolchain/cupidc_pp_lex.cc",
    "toolchain/cupidc_pp.h",
    "toolchain/cupidc_pp_internal.h",
    "toolchain/cupidc_type.cc",
    "toolchain/cupidc_type.h",
    "toolchain/cupiddis.cc",
    "toolchain/cupiddis_order.cc",
    "toolchain/cupiddis_policy.cc",
    "toolchain/cupiddis_raw.cc",
    "toolchain/cupiddis_render_code.cc",
    "toolchain/cupiddis_render_metadata.cc",
    "toolchain/cupiddis.h",
    "toolchain/cupiddis_internal.h",
    "toolchain/cupiddis_main.cc",
    "toolchain/cupidld.cc",
    "toolchain/cupidld.h",
    "toolchain/cupidld_main.cc",
    "toolchain/cupidobj.cc",
    "toolchain/cupidobj.h",
    "toolchain/cupidobj_install_sources.inc",
    "toolchain/cupidobj_iso.inc",
    "toolchain/cupidobj_main.cc",
    "toolchain/cupidobj_profile_manifest.inc",
    "toolchain/disk_image.cc",
    "toolchain/disk_image.h",
    "toolchain/elf32.cc",
    "toolchain/elf32.h",
    "toolchain/fat16_name_profiles.inc",
    "toolchain/fat16_names.cc",
    "toolchain/fat16_names.h",
    "toolchain/fat16_stage.cc",
    "toolchain/fat16_stage.h",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-linux/runtime.cc",
    "toolchain/hosted/i386-linux/start.asm",
    "toolchain/hosted/i386-windows/cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/generation_clock.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
    "toolchain/hosted/i386-windows/publication_runtime.cc",
    "toolchain/hosted/i386-windows/publication_start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/start.asm",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/windows_utf8.cc",
    "toolchain/iso_fixture_bundle.cc",
    "toolchain/iso_fixture_bundle.h",
    "toolchain/native_utf8.h",
    "toolchain/path_encoding.cc",
    "toolchain/path_encoding.h",
    "toolchain/pe32.h",
    "toolchain/pe32_impl.h",
    "toolchain/seed_manifest.cc",
    "toolchain/seed_manifest.h",
    "toolchain/seed_release.cc",
    "toolchain/seed_release.h",
    "toolchain/tests/hosted_i386_windows_contract.cc",
    "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    "toolchain/user_syscall_abi.cc",
    "toolchain/user_syscall_abi.h",
    "toolchain/x86.cc",
    "toolchain/x86_decode.cc",
    "toolchain/x86_encode.cc",
    "toolchain/x86.h",
    "toolchain/x86_internal.h",
)
# SDK publication can use the Windows cohort from either Windows or WSL.
TOOLCHAIN_MANIFEST_WINDOWS_SEED_INPUTS = (
    'bootstrap/seeds/i386-windows/manifest.json',
    'bootstrap/seeds/i386-windows/cupidasm.exe',
    'bootstrap/seeds/i386-windows/cupidc.exe',
    'bootstrap/seeds/i386-windows/cupiddis.exe',
    'bootstrap/seeds/i386-windows/cupidld.exe',
    'bootstrap/seeds/i386-windows/cupidobj.exe',
    'bootstrap/seeds/i386-windows/cupidbuild.exe',
)
TOOLCHAIN_MANIFEST_CONTRACT_TRANSFORM_INPUTS = frozenset(
    {
        "toolchain/Makefile",
        "toolchain/build/cupidc-contracts/manifest.json",
        "bootstrap/seeds/release.json",
        *TOOLCHAIN_MANIFEST_CONTRACT_ARTIFACT_INPUTS,
        *TOOLCHAIN_MANIFEST_PUBLICATION_INPUTS,
        *TOOLCHAIN_MANIFEST_BOOTSTRAP_INPUTS,
        *LINUX_BOOTSTRAP_SEED_INPUTS,
        *TOOLCHAIN_MANIFEST_WINDOWS_SEED_INPUTS,
    }
)
HOST_BOOTSTRAP_INPUTS = (
    "bootstrap/host/Makefile", "bootstrap/host/blocks.asm", "bootstrap/host/driver.cc", "bootstrap/host/layout.cc",
    "bootstrap/host/entry.mk", "bootstrap/host/source-paths.txt", "bootstrap/host/extra-files.txt",
    "toolchain/cupidbuild/observed_file.cc", "toolchain/cupidbuild/observed_file.h",
    "toolchain/cupidbuild/object_receipt.cc", "toolchain/cupidbuild/object_receipt.h",
    "bootstrap/host/inputs.inc", "bootstrap/host/generations.inc", "bootstrap/host/sdk.inc",
)
TOOLCHAIN_MANIFEST_BUILD_TOOLS = [
    "cupid_assembler",
    "cupid_builder",
    "cupid_c_compiler",
    "cupid_c_contract",
    "cupid_linker",
]
TOOL_MARKERS = (
    ("build-iso --seed-manifest", "cupid_object"),
    ("image --seed-manifest", "cupid_object"),
    ("gen-big --seed-manifest", "cupid_assembler"),
    ("assemble-bootloader --seed-manifest", "cupid_assembler"),
    ("assemble-bootloader --seed-manifest", "cupid_disassembler"),
    ("assemble-smp-trampoline --seed-manifest", "cupid_assembler"),
    ("assemble-smp-trampoline --seed-manifest", "cupid_disassembler"),
    ("assemble-iso-pattern --seed-manifest", "cupid_assembler"),
    ("assemble-iso-pattern --seed-manifest", "cupid_disassembler"),
    ("assemble-cupidasm-object --seed-manifest", "cupid_assembler"),
    ("assemble-cupidasm-object --seed-manifest", "cupid_disassembler"),
    (
        "$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX)",
        "cupid_builder",
    ),
    ("publish-iso-fixture --root", "cupid_object"),
    ("cupidbuild.$(PRODUCTION_SEED_SUFFIX) image --root", "cupid_object"),
    ("$(KERNEL_PUBLISHER)", "cupid_builder"),
    ("compile-kernel --seed-manifest", "cupid_c_compiler"),
    ("compile-doom --seed-manifest", "cupid_c_compiler"),
    ("compile-production --seed-manifest", "cupid_c_compiler"),
    ("compile-user --seed-manifest", "cupid_c_compiler"),
    ("link-user --seed-manifest", "cupid_disassembler"),
    ("link-user --seed-manifest", "cupid_linker"),
    ("flatten-kernel --seed-manifest", "cupid_disassembler"),
    ("flatten-kernel --seed-manifest", "cupid_object"),
    ("generate-ksyms --seed-manifest", "cupid_disassembler"),
    ("generate-ksyms --seed-manifest", "cupid_object"),
    ("generate-profile-manifest --seed-manifest", "cupid_object"),
    ("validate-code --seed-manifest", "cupid_disassembler"),
    ("validate-code --seed-manifest", "cupid_object"),
    ("mksyms --seed-manifest", "cupid_disassembler"),
    ("mksyms --seed-manifest", "cupid_object"),
    ("embed-jpeg --seed-manifest", "cupid_object"),
    ("$(CUPIDDIS)", "cupid_disassembler"),
    ("$(CUPIDDIS)", "host_python"),
    ("$(CUPIDASM)", "cupid_assembler"),
    ("$(CUPIDASM)", "host_python"),
    ("$(CUPIDLD_USER_LINK)", "cupid_disassembler"),
    ("$(CUPIDLD_USER_LINK)", "cupid_linker"),
    ("$(CUPIDLD_USER_LINK)", "host_python"),
    ("$(CUPIDLD)", "cupid_linker"),
    ("$(CUPIDOBJ)", "cupid_object"),
    ("$(CUPIDOBJ_APPS)", "cupid_object"),
    ("$(CUPIDC_PRODUCTION_COMPILE)", "cupid_c_compiler"),
    ("$(CUPIDC_PRODUCTION_COMPILE)", "host_python"),
    ("$(CUPIDC_KERNEL_COMPILE)", "cupid_c_compiler"),
    ("$(CUPIDC_KERNEL_COMPILE)", "host_python"),
    ("$(CC)", "host_c_compiler"),
    ("$(ASM)", "nasm"),
    ("$(LD)", "host_linker"),
    ("$(OBJCOPY)", "host_object_copy"),
    ("$(NM)", "host_symbol_reader"),
    ("$(TOOLCHAIN_MANIFEST_CONTRACT)", "cupid_builder"),
    ("bootstrap/host/Makefile sdk", "cupid_assembler"),
    ("bootstrap/host/Makefile sdk", "cupid_builder"),
    ("bootstrap/host/Makefile sdk", "cupid_c_compiler"),
    ("bootstrap/host/Makefile sdk", "cupid_c_contract"),
    ("bootstrap/host/Makefile sdk", "cupid_linker"),
    ("$(USER_SYSCALL_ABI)", "cupid_assembler"),
    ("$(USER_SYSCALL_ABI)", "cupid_c_compiler"),
    ("$(USER_SYSCALL_ABI)", "cupid_c_contract"),
    ("$(USER_SYSCALL_ABI)", "cupid_linker"),
    ("$(USER_SYSCALL_ABI)", "host_python"),
    ("$(PYTHON)", "host_python"),
    ("$(MAKE)", "make"),
)
USER_SYSCALL_ABI_SOURCE_INPUTS = (
    "kernel/core/types.h",
    "kernel/core/syscall.h",
    "kernel/core/syscall.cc",
    "kernel/fs/vfs.h",
    "kernel/network/socket.h",
    "user/cupid.h",
)
USER_SYSCALL_ABI_NATIVE_BUILD_INPUTS = (
    "kernel/core/syscall.cc",
    "kernel/core/syscall.h",
    "kernel/core/types.h",
    "kernel/fs/vfs.h",
    "kernel/network/socket.h",
    "toolchain/ctool.cc",
    "toolchain/ctool.h",
    "toolchain/ctool_host.cc",
    "toolchain/ctool_host.h",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-linux/runtime.cc",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/tests/user_syscall_abi_contract.cc",
    "toolchain/user_syscall_abi.cc",
    "toolchain/user_syscall_abi.h",
    "tools/bootstrap_toolchain.py",
    "tools/cupidc_toolchain_contracts.py",
    "tools/user_syscall_abi.py",
    "user/cupid.h",
)
USER_SYSCALL_ABI_PUBLICATION_INPUTS = (
    "kernel/core/syscall.cc",
    "kernel/core/syscall.h",
    "kernel/core/types.h",
    "kernel/fs/vfs.h",
    "kernel/lang/as_elf.cc",
    "kernel/lang/as_elf.h",
    "kernel/network/socket.h",
    "toolchain/Makefile",
    "toolchain/artifact_size_policy.h",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/ctool.h",
    "toolchain/ctool_host.h",
    "toolchain/cupidasm.h",
    "toolchain/cupidasm_internal.h",
    "toolchain/cupidbuild.h",
    "toolchain/cupidbuild_artifacts.h",
    "toolchain/cupidbuild_disk_input_discovery.h",
    "toolchain/cupidbuild_disk_integer.h",
    "toolchain/cupidbuild_disk_options.h",
    "toolchain/cupidbuild_host.h",
    "toolchain/cupidbuild_iso.h",
    "toolchain/cupidbuild_iso_capture.h",
    "toolchain/cupidbuild_iso_image.h",
    "toolchain/cupidbuild_iso_publication.h",
    "toolchain/cupidbuild_jpeg.h",
    "toolchain/cupidbuild_source_file.h",
    "toolchain/cupidbuild_source_path.h",
    "toolchain/cupidbuild_source_stage.h",
    "toolchain/cupidbuild_user_abi.h",
    "toolchain/cupidc_emit.h",
    "toolchain/cupidc_emit_internal.h",
    "toolchain/cupidc_frontend.h",
    "toolchain/cupidc_frontend_internal.h",
    "toolchain/cupidc_ir.h",
    "toolchain/cupidc_ir_internal.h",
    "toolchain/cupidc_pp.h",
    "toolchain/cupidc_pp_internal.h",
    "toolchain/cupidc_type.h",
    "toolchain/cupiddis.h",
    "toolchain/cupiddis_internal.h",
    "toolchain/cupidld.h",
    "toolchain/cupidobj.h",
    "toolchain/disk_image.h",
    "toolchain/elf32.h",
    "toolchain/fat16_names.h",
    "toolchain/fat16_stage.h",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-windows/cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
    "toolchain/hosted/i386-windows/publication_runtime.cc",
    "toolchain/hosted/i386-windows/publication_start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/start.asm",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/utf8_long_path_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/windows_utf8.cc",
    "toolchain/iso_fixture_bundle.h",
    "toolchain/native_utf8.h",
    "toolchain/path_encoding.cc",
    "toolchain/path_encoding.h",
    "toolchain/pe32.h",
    "toolchain/pe32_impl.h",
    "toolchain/seed_manifest.h",
    "toolchain/seed_release.h",
    "toolchain/tests/core_contract.cc",
    "toolchain/tests/cupidasm_contract.cc",
    "toolchain/tests/cupidasm_demos_contract.cc",
    "toolchain/tests/cupidasm_kernel_elf_contract.cc",
    "toolchain/tests/cupidasm_publication_contract.inc",
    "toolchain/tests/cupidasm_source_contract.inc",
    "toolchain/tests/cupidc_exact_floating_literal_fixture.h",
    "toolchain/tests/cupidc_frontend_contract.cc",
    "toolchain/tests/cupidc_ir_contract.cc",
    "toolchain/tests/cupidc_kernel_simd_fixture.h",
    "toolchain/tests/cupidc_layout_stress_contract.inc",
    *CUPIDC_OBJECT_TEST_INPUTS,
    "toolchain/tests/cupidc_object_contract.cc",
    "toolchain/tests/cupidc_pp_active_cases.inc",
    "toolchain/tests/cupidc_pp_conditional_cases.inc",
    "toolchain/tests/cupidc_pp_contract.cc",
    "toolchain/tests/cupidc_pp_directive_contract.inc",
    "toolchain/tests/cupidc_pp_include_contract.inc",
    "toolchain/tests/cupidc_pp_macro_contract.inc",
    "toolchain/tests/cupidc_pp_source_contract.inc",
    "toolchain/tests/cupidc_source_spelling_fixture.h",
    "toolchain/tests/cupidc_static_long_double_arithmetic_fixture.h",
    "toolchain/tests/cupidc_static_long_double_control_fixture.h",
    "toolchain/tests/cupidc_static_long_double_integer_fixture.h",
    "toolchain/tests/cupidc_type_contract.cc",
    "toolchain/tests/cupiddis/contract.h",
    "toolchain/tests/cupiddis/images_contract.cc",
    "toolchain/tests/cupiddis/raw_contract.cc",
    "toolchain/tests/cupiddis_contract.cc",
    "toolchain/tests/cupidld_contract.cc",
    "toolchain/tests/cupidld_pe32_cases.inc",
    "toolchain/tests/cupidobj_contract.cc",
    "toolchain/tests/cupidobj_image_contract.inc",
    "toolchain/tests/elf32_contract.cc",
    "toolchain/tests/hosted_i386_runtime_contract.cc",
    "toolchain/tests/hosted_i386_windows_contract.cc",
    "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    "toolchain/tests/toolchain_manifest_contract.cc",
    "toolchain/tests/user_syscall_abi_contract.cc",
    "toolchain/tests/x86_active_cases.inc",
    "toolchain/tests/x86_catalogue_contract.inc",
    "toolchain/tests/x86_contract.cc",
    "toolchain/tests/x86_inline_cases.inc",
    "toolchain/tests/x86_integer_contract.inc",
    "toolchain/tests/x86_operand_contract.inc",
    "toolchain/user_syscall_abi.h",
    "toolchain/x86.cc",
    "toolchain/x86.h",
    "toolchain/x86_internal.h",
    "tools/__init__.py",
    "tools/bootstrap_stage_release.py",
    "tools/bootstrap_toolchain.py",
    "tools/bootstrap_user_abi.py",
    "tools/cupidc_toolchain_contracts.py",
    "tools/seed_release_identity.py",
    "tools/user_syscall_abi.py",
    "user/cupid.h",
)
USER_SYSCALL_ABI_BOOTSTRAP_SOURCE_INPUTS = (
    "link.ld",
    "toolchain/artifact_size_policy.cc",
    "toolchain/artifact_size_policy.h",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/ctool.cc",
    "toolchain/ctool.h",
    "toolchain/ctool_host.cc",
    "toolchain/ctool_host.h",
    "toolchain/cupidasm.cc",
    "toolchain/cupidasm_elf.cc",
    "toolchain/cupidasm_expr.cc",
    "toolchain/cupidasm_layout.cc",
    "toolchain/cupidasm_lex.cc",
    "toolchain/cupidasm_parse.cc",
    "toolchain/cupidasm_raw.cc",
    "toolchain/cupidasm.h",
    "toolchain/cupidasm_internal.h",
    "toolchain/cupidasm_main.cc",
    "toolchain/cupidbuild.cc",
    "toolchain/cupidbuild.h",
    "toolchain/cupidbuild_artifacts.cc",
    "toolchain/cupidbuild_artifacts.h",
    "toolchain/cupidbuild_compile_inputs.inc",
    "toolchain/cupidbuild_compile_profile.inc",
    "toolchain/cupidbuild_disk_image.inc",
    "toolchain/cupidbuild_disk_input_discovery.cc",
    "toolchain/cupidbuild_disk_input_discovery.h",
    "toolchain/cupidbuild_disk_integer.cc",
    "toolchain/cupidbuild_disk_integer.h",
    "toolchain/cupidbuild_disk_integer_tables.inc",
    "toolchain/cupidbuild_disk_options.cc",
    "toolchain/cupidbuild_disk_options.h",
    "toolchain/cupidbuild_host.cc",
    "toolchain/cupidbuild_host.h",
    "toolchain/cupidbuild_host_candidate_store.inc",
    "toolchain/cupidbuild_host_external_inputs.inc",
    "toolchain/cupidbuild_host_frozen_inputs.inc",
    "toolchain/cupidbuild_host_source_paths.inc",
    "toolchain/cupidbuild_host_checked_process.inc",
    "toolchain/cupidbuild_host_input_snapshots.inc",
    "toolchain/cupidbuild_host_linux.inc",
    "toolchain/cupidbuild_host_observer.inc",
    "toolchain/cupidbuild_host_observer_binding.inc",
    "toolchain/cupidbuild_host_observer_inventory.inc",
    "toolchain/cupidbuild_host_observer_workers.inc",
    "toolchain/cupidbuild_host_posix.inc",
    "toolchain/cupidbuild_host_private_workspace.inc",
    "toolchain/cupidbuild_host_profile_parent.inc",
    "toolchain/cupidbuild_host_publication.inc",
    "toolchain/cupidbuild_host_publication_lock.inc",
    "toolchain/cupidbuild_host_transaction_lifetime.inc",
    "toolchain/cupidbuild_host_windows.inc",
    "toolchain/cupidbuild_iso.cc",
    "toolchain/cupidbuild_iso.h",
    "toolchain/cupidbuild_iso_capture.cc",
    "toolchain/cupidbuild_iso_capture.h",
    "toolchain/cupidbuild_iso_image.cc",
    "toolchain/cupidbuild_iso_image.h",
    "toolchain/cupidbuild_iso_publication.cc",
    "toolchain/cupidbuild_iso_publication.h",
    "toolchain/cupidbuild_jpeg.h",
    "toolchain/cupidbuild_kernel_image.inc",
    "toolchain/cupidbuild_main.cc",
    "toolchain/cupidbuild_sdk_generation_windows.inc",
    "toolchain/cupidbuild_source_file.cc",
    "toolchain/cupidbuild_source_file.h",
    "toolchain/cupidbuild_source_path.cc",
    "toolchain/cupidbuild_source_path.h",
    "toolchain/cupidbuild_source_stage.cc",
    "toolchain/cupidbuild_source_stage.h",
    "toolchain/cupidbuild_user_abi.cc",
    "toolchain/cupidbuild_user_abi.h",
    "toolchain/cupidbuild_validation.inc",
    "toolchain/cupidc_emit.cc",
    "toolchain/cupidc_emit_asm.cc",
    "toolchain/cupidc_emit_asm_registers.cc",
    "toolchain/cupidc_emit_asm_x87.cc",
    "toolchain/cupidc_emit_calls.cc",
    "toolchain/cupidc_emit_data.cc",
    "toolchain/cupidc_emit_file_assembly.cc",
    "toolchain/cupidc_emit_float.cc",
    "toolchain/cupidc_emit_functions.cc",
    "toolchain/cupidc_emit_instructions.cc",
    "toolchain/cupidc_emit_types.cc",
    "toolchain/cupidc_emit_wide.cc",
    "toolchain/cupidc_emit_x86.cc",
    "toolchain/cupidc_emit.h",
    "toolchain/cupidc_emit_internal.h",
    "toolchain/cupidc_frontend.cc",
    "toolchain/cupidc_frontend_addresses.cc",
    "toolchain/cupidc_frontend_assembly_operands.cc",
    "toolchain/cupidc_frontend_assembly_validation.cc",
    "toolchain/cupidc_frontend_attributes.cc",
    "toolchain/cupidc_frontend_bindings.cc",
    "toolchain/cupidc_frontend_composite.cc",
    "toolchain/cupidc_frontend_constant_expression.cc",
    "toolchain/cupidc_frontend_conversions.cc",
    "toolchain/cupidc_frontend_declarations.cc",
    "toolchain/cupidc_frontend_declarators.cc",
    "toolchain/cupidc_frontend_definitions.cc",
    "toolchain/cupidc_frontend_floating_constants.cc",
    "toolchain/cupidc_frontend_initializers.cc",
    "toolchain/cupidc_frontend_layout_queries.cc",
    "toolchain/cupidc_frontend_literals.cc",
    "toolchain/cupidc_frontend_operators.cc",
    "toolchain/cupidc_frontend_postfix.cc",
    "toolchain/cupidc_frontend_publish.cc",
    "toolchain/cupidc_frontend_statements.cc",
    "toolchain/cupidc_frontend_static_values.cc",
    "toolchain/cupidc_frontend_syntax_nodes.cc",
    "toolchain/cupidc_frontend_types.cc",
    "toolchain/cupidc_frontend.h",
    "toolchain/cupidc_frontend_internal.h",
    "toolchain/cupidc_ir.cc",
    "toolchain/cupidc_ir_arithmetic.cc",
    "toolchain/cupidc_ir_assembly.cc",
    "toolchain/cupidc_ir_control.cc",
    "toolchain/cupidc_ir_expressions.cc",
    "toolchain/cupidc_ir_functions.cc",
    "toolchain/cupidc_ir_initializers.cc",
    "toolchain/cupidc_ir_stack.cc",
    "toolchain/cupidc_ir_stores.cc",
    "toolchain/cupidc_ir_types.cc",
    "toolchain/cupidc_ir.h",
    "toolchain/cupidc_ir_internal.h",
    "toolchain/cupidc_main.cc",
    "toolchain/cupidc_pp.cc",
    "toolchain/cupidc_pp_condition.cc",
    "toolchain/cupidc_pp_directives.cc",
    "toolchain/cupidc_pp_expand.cc",
    "toolchain/cupidc_pp_lex.cc",
    "toolchain/cupidc_pp.h",
    "toolchain/cupidc_pp_internal.h",
    "toolchain/cupidc_type.cc",
    "toolchain/cupidc_type.h",
    "toolchain/cupiddis.cc",
    "toolchain/cupiddis_order.cc",
    "toolchain/cupiddis_policy.cc",
    "toolchain/cupiddis_raw.cc",
    "toolchain/cupiddis_render_code.cc",
    "toolchain/cupiddis_render_metadata.cc",
    "toolchain/cupiddis.h",
    "toolchain/cupiddis_internal.h",
    "toolchain/cupiddis_main.cc",
    "toolchain/cupidld.cc",
    "toolchain/cupidld.h",
    "toolchain/cupidld_main.cc",
    "toolchain/cupidobj.cc",
    "toolchain/cupidobj.h",
    "toolchain/cupidobj_install_sources.inc",
    "toolchain/cupidobj_iso.inc",
    "toolchain/cupidobj_main.cc",
    "toolchain/cupidobj_profile_manifest.inc",
    "toolchain/disk_image.cc",
    "toolchain/disk_image.h",
    "toolchain/elf32.cc",
    "toolchain/elf32.h",
    "toolchain/fat16_name_profiles.inc",
    "toolchain/fat16_names.cc",
    "toolchain/fat16_names.h",
    "toolchain/fat16_stage.cc",
    "toolchain/fat16_stage.h",
    "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
    "toolchain/hosted/i386-linux/include/direct.h",
    "toolchain/hosted/i386-linux/include/errno.h",
    "toolchain/hosted/i386-linux/include/stddef.h",
    "toolchain/hosted/i386-linux/include/stdint.h",
    "toolchain/hosted/i386-linux/include/stdio.h",
    "toolchain/hosted/i386-linux/include/stdlib.h",
    "toolchain/hosted/i386-linux/include/string.h",
    "toolchain/hosted/i386-linux/include/unistd.h",
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-linux/runtime.cc",
    "toolchain/hosted/i386-linux/start.asm",
    "toolchain/hosted/i386-windows/cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/generation_clock.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
    "toolchain/hosted/i386-windows/publication_runtime.cc",
    "toolchain/hosted/i386-windows/publication_start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/start.asm",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/windows_utf8.cc",
    "toolchain/iso_fixture_bundle.cc",
    "toolchain/iso_fixture_bundle.h",
    "toolchain/native_utf8.h",
    "toolchain/path_encoding.cc",
    "toolchain/path_encoding.h",
    "toolchain/pe32.h",
    "toolchain/pe32_impl.h",
    "toolchain/seed_manifest.cc",
    "toolchain/seed_manifest.h",
    "toolchain/seed_release.cc",
    "toolchain/seed_release.h",
    "toolchain/tests/hosted_i386_windows_contract.cc",
    "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    "toolchain/user_syscall_abi.cc",
    "toolchain/user_syscall_abi.h",
    "toolchain/x86.cc",
    "toolchain/x86_decode.cc",
    "toolchain/x86_encode.cc",
    "toolchain/x86.h",
    "toolchain/x86_internal.h",
)
TOOLCHAIN_CONTRACT_LINUX_INPUTS = tuple(
    sorted(
        set(USER_SYSCALL_ABI_PUBLICATION_INPUTS)
        | set(USER_SYSCALL_ABI_BOOTSTRAP_SOURCE_INPUTS)
        | set(LINUX_BOOTSTRAP_SEED_INPUTS)
    )
)
TOOLCHAIN_CONTRACT_CUPIDASM_OWNERSHIP_INPUTS = tuple(
    path
    for path in TOOLCHAIN_CONTRACT_LINUX_INPUTS
    if Path(path).suffix.lower() in {".asm", ".s"}
)
USER_SYSCALL_ABI_CHECKED_SEED_INPUTS = WINDOWS_PRODUCTION_SEED_INPUTS
USER_SYSCALL_ABI_AUDIT_INPUTS = tuple(
    sorted(
        set(USER_SYSCALL_ABI_NATIVE_BUILD_INPUTS)
        | set(USER_SYSCALL_ABI_CHECKED_SEED_INPUTS)
    )
)
CUPIDC_KERNEL_CONTROL_FILES = (
    "tools/cupidc_kernel_compile.py",
    "tools/cupidc_kernel_inputs.py",
    "tools/cupidc_i386_object.py",
    "tools/kernel_cupidc_frontier.py",
    "tools/bootstrap_toolchain.py",
    "bootstrap/seeds/i386-windows/manifest.json",
)
CUPIDC_PRODUCTION_CONTROL_FILES = (
    "tools/cupidc_production_compile.py",
    "tools/cupidc_production_frontier.py",
    "tools/cupidld_user_link.py",
    "tools/native_user_toolchain.py",
)
EXCLUDED_SOURCE_TREES = {".agents", ".git", "__pycache__", "build", "templeos"}

# These relations cannot be inferred from byte identity: the older sources have
# diverged from the active implementation or changed language/path. Keep the
# project-specific audit decisions explicit and validate the target against the
# active graph before reporting one.
KNOWN_SOURCE_RELATIONS = {
    "src/apps/legacy/cupidc.cc": ("historical_copy_of", "kernel/lang/cupidc.cc"),
    "src/apps/legacy/cupidc_lex.cc": ("historical_copy_of", "kernel/lang/cupidc_lex.cc"),
    "src/apps/legacy/cupidc_parse.cc": (
        "historical_copy_of",
        "kernel/lang/cupidc_parse.cc",
    ),
    "src/apps/legacy/fat16.cc": ("historical_copy_of", "kernel/fs/fat16.cc"),
    "src/apps/legacy/fat16_vfs.cc": ("historical_copy_of", "kernel/fs/fat16_vfs.cc"),
    "src/apps/legacy/kernel.cc": ("historical_copy_of", "kernel/core/kernel.cc"),
    "src/apps/legacy/old_cc2.cc": ("superseded_by", "kernel/lang/cupidc.cc"),
    "src/apps/legacy/old_cc2_single.cc": ("superseded_by", "kernel/lang/cupidc.cc"),
    "src/apps/legacy/terminal_app.cc": ("historical_copy_of", "kernel/gui/terminal_app.cc"),
    "src/kernel/scheduler/legacy/scheduler.cc": ("superseded_by", "kernel/core/process.cc"),
    "src/kernel/scheduler/legacy/scheduler.h": ("superseded_by", "kernel/core/process.h"),
    "src/kernel/gui/legacy/notepad.cc": ("superseded_by", "src/apps/bin/notepad.cc"),
    "src/kernel/gui/legacy/terminal_ansi.cc": ("superseded_by", "kernel/gui/ansi.cc"),
}

KNOWN_UNREACHABLE_SOURCE_POLICIES = {
    "src/kernel/cpu/simd_intrin.h": (
        "host_fixture",
        "CupidC vector declarations loaded by the frontend and object contracts",
    ),
    "src/kernel/lang/runtime/cupidc_runtime.h": (
        "dormant",
        "private declarations for the unlinked runtime draft",
    ),
    "src/kernel/lang/runtime/cupidc_runtime.cc": (
        "dormant",
        "unlinked runtime draft outside the supported build roots",
    ),
    "tests/fixtures/kernel/kernel_exec_contract.cc": (
        "host_fixture",
        "native kernel behavior fixture compiled by the host test harness",
    ),
    "tests/fixtures/kernel/kernel_process_contract.cc": (
        "host_fixture",
        "native kernel behavior fixture compiled by the host test harness",
    ),
    "tests/fixtures/usb/usb_interrupt_ownership_contract.cc": (
        "host_fixture",
        "native USB behavior fixture compiled by the host test harness",
    ),
    "tests/fixtures/usb/usb_ehci_quiescence_contract.cc": (
        "host_fixture",
        "native EHCI shutdown fixture compiled by the host test harness",
    ),
    "tests/fixtures/usb/usb_msc_lifetime_contract.cc": (
        "host_fixture",
        "native USB behavior fixture compiled by the host test harness",
    ),
    "tests/fixtures/usb/usb_reconciliation_runtime.cc": (
        "host_fixture",
        "native USB behavior fixture compiled by the host test harness",
    ),
    "tests/fixtures/usb/usb_uhci_quiescence_contract.cc": (
        "host_fixture",
        "native UHCI shutdown fixture compiled by the host test harness",
    ),
    "bootstrap/guest/cupidc_guest_linux_contract.cc": (
        "host_fixture",
        "Linux syscall fixture for the opt-in toolchain workers",
    ),
    "bootstrap/guest/engine_image.cc": (
        "host_fixture",
        "external compiler image loader used by the Linux fixed-point test",
    ),
    "bootstrap/guest/engine_image.h": (
        "host_fixture",
        "image-plan interface used by the Linux fixed-point test",
    ),
    "bootstrap/guest/engine_linux_contract.cc": (
        "host_fixture",
        "Linux harness for the opt-in freestanding compiler fixed-point test",
    ),
    "toolchain/tests/shared/elf32/elf32_oracle.cc": (
        "host_oracle",
        "optional host compiler input for ELF32 reader comparison",
    ),
    "toolchain/tests/cupiddis/cupiddis_kernel_adapter_contract.cc": (
        "host_oracle",
        "native public kernel-adapter contract outside production build roots",
    ),
    "toolchain/tests/shared/abi/user_abi_allocation_probe.cc": (
        "host_fixture",
        "native syscall ABI allocation-failure probe compiled by the host test harness",
    ),
    "toolchain/tests/shared/abi/user_abi_observer_probe.cc": (
        "host_fixture",
        "native syscall ABI observer-failure probe compiled by the host test harness",
    ),
}
KNOWN_ACTIVE_ASSEMBLY_POLICIES: dict[str, tuple[str, str]] = {}
ACTIVE_ASSEMBLY_POLICY_CLASSIFICATIONS = {"host_fixture", "host_oracle"}

SOURCE_SUFFIX_POLICY_KEYS = {
    "residual_c_sources",
    "runtime_delivery_sources",
    "schema",
    "unreachable_cupid_c_sources",
}
SOURCE_SUFFIX_CLASSIFICATIONS = {
    "dormant",
    "exact_duplicate",
    "explicitly_excluded",
    "historical_copy",
    "host_fixture",
    "host_oracle",
    "not_reached",
    "superseded",
}


@dataclass
class BuildModel:
    """One supported Make root normalized to repository-relative paths."""

    directory: str
    root_target: str
    rules: dict[str, MakeRule]
    reachable: set[str]
    direct_sources: set[str]
    generated_sources: set[str]
    forced_sources: set[str]
    includes_by_source: dict[str, list[str]]
    include_search_paths: list[str]
    transforms: list[dict[str, object]]


CPreprocessorProfile = preprocessing.CPreprocessorProfile
CPreprocessorActiveCasesManifest = preprocessing.CPreprocessorActiveCasesManifest
_render_c_preprocessor_active_cases = preprocessing.render_active_cases
_c_preprocessor_translation_unit_contract = preprocessing.translation_unit_contract


_C_PP_INCLUDE_BOTH = "(CTOOL_C_PP_INCLUDE_QUOTED | CTOOL_C_PP_INCLUDE_ANGLE)"
_C_PP_PROFILE_ROWS = (
    CPreprocessorProfile(
        name="KERNEL_I386",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="DOOM_COMPAT_I386",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_TRUE",
        compatibility_pointer_conversions="CTOOL_TRUE",
    ),
    CPreprocessorProfile(
        name="DOOM_TREE_I386",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_TRUE",
        compatibility_pointer_conversions="CTOOL_TRUE",
    ),
    CPreprocessorProfile(
        name="USER_I386",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="FREESTANDING_I386",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="CUPID_RUNTIME",
        mode="CTOOL_C_PP_MODE_CUPID",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_FALSE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_TOOLCHAIN_64",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_KERNEL_BRIDGE_64",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_LINUX",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_WINDOWS",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_KERNEL_BRIDGE",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_FALSE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_LINUX_GNU",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_WINDOWS_UTF8",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_WINDOWS_PUBLICATION",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_WINDOWS_BUILD",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
    CPreprocessorProfile(
        name="HOSTED_I386_WINDOWS_UTF8_GNU",
        mode="CTOOL_C_PP_MODE_C11",
        gnu_extensions="CTOOL_TRUE",
        hosted_environment="CTOOL_TRUE",
        implicit_function_declarations="CTOOL_FALSE",
        compatibility_pointer_conversions="CTOOL_FALSE",
    ),
)
_C_PP_HOSTED_PROFILES = frozenset(
    profile.name
    for profile in _C_PP_PROFILE_ROWS
    if profile.hosted_environment == "CTOOL_TRUE"
)
_C_PP_KERNEL_INCLUDE_ROOTS = (
    "/kernel",
    "/kernel/audio",
    "/kernel/core",
    "/kernel/cpu",
    "/kernel/crypto",
    "/kernel/doom",
    "/kernel/fs",
    "/kernel/gfx",
    "/kernel/gui",
    "/kernel/lang",
    "/kernel/mm",
    "/kernel/network",
    "/kernel/smp",
    "/kernel/tls",
    "/kernel/usb",
    "/kernel/util",
    "/drivers",
    "/toolchain",
)
_C_PP_DOOM_EXTRA_INCLUDE_ROOTS = (
    "/kernel/doom/src",
    "/kernel/doom/src/include_stubs",
)
_C_PP_COMMON_I386_MACROS = (
    ("__GNUC__", "1"),
    ("__SIZEOF_POINTER__", "4"),
    ("__ORDER_LITTLE_ENDIAN__", "1234"),
    ("__ORDER_BIG_ENDIAN__", "4321"),
    ("__ORDER_PDP_ENDIAN__", "3412"),
    ("__BYTE_ORDER__", "__ORDER_LITTLE_ENDIAN__"),
)
_C_PP_ACTIVE_COUNTS = {
    "KERNEL_I386": 187,
    "DOOM_COMPAT_I386": 3,
    "DOOM_TREE_I386": 80,
    "USER_I386": 3,
    "FREESTANDING_I386": 1,
    "CUPID_RUNTIME": 107,
    "HOSTED_TOOLCHAIN_64": 0,
    "HOSTED_KERNEL_BRIDGE_64": 0,
    "HOSTED_I386_LINUX": 156,
    "HOSTED_I386_WINDOWS": 9,
    "HOSTED_I386_KERNEL_BRIDGE": 2,
    "HOSTED_I386_LINUX_GNU": 3,
    "HOSTED_I386_WINDOWS_UTF8": 1,
    "HOSTED_I386_WINDOWS_PUBLICATION": 1,
    "HOSTED_I386_WINDOWS_BUILD": 1,
    "HOSTED_I386_WINDOWS_UTF8_GNU": 1,
}
_C_PP_HOSTED_I386_STRICT_CASES = (
    "/toolchain/artifact_size_policy.cc",
    "/toolchain/cupidbuild_artifacts.cc",
    "/toolchain/contract_parse_internal.cc",
    "/toolchain/ctool.cc",
    "/toolchain/ctool_host.cc",
    "/toolchain/cupidbuild.cc",
    "/toolchain/cupidbuild_host.cc",
    "/toolchain/cupidbuild_main.cc",
    "/toolchain/cupidbuild_iso.cc",
    "/toolchain/cupidbuild_iso_capture.cc",
    "/toolchain/cupidbuild_iso_image.cc",
    "/toolchain/cupidbuild_iso_publication.cc",
    "/toolchain/user_syscall_abi.cc",
    "/toolchain/cupidbuild_user_abi.cc",
    "/toolchain/cupidasm.cc",
    "/toolchain/cupidasm_elf.cc",
    "/toolchain/cupidasm_expr.cc",
    "/toolchain/cupidasm_layout.cc",
    "/toolchain/cupidasm_lex.cc",
    "/toolchain/cupidasm_parse.cc",
    "/toolchain/cupidasm_raw.cc",
    "/toolchain/cupidasm_main.cc",
    "/toolchain/cupidc_emit.cc",
    "/toolchain/cupidc_emit_asm.cc",
    "/toolchain/cupidc_emit_asm_registers.cc",
    "/toolchain/cupidc_emit_asm_x87.cc",
    "/toolchain/cupidc_emit_calls.cc",
    "/toolchain/cupidc_emit_data.cc",
    "/toolchain/cupidc_emit_file_assembly.cc",
    "/toolchain/cupidc_emit_float.cc",
    "/toolchain/cupidc_emit_functions.cc",
    "/toolchain/cupidc_emit_instructions.cc",
    "/toolchain/cupidc_emit_types.cc",
    "/toolchain/cupidc_emit_wide.cc",
    "/toolchain/cupidc_emit_x86.cc",
    "/toolchain/cupidc_frontend.cc",
    "/toolchain/cupidc_frontend_addresses.cc",
    "/toolchain/cupidc_frontend_assembly_operands.cc",
    "/toolchain/cupidc_frontend_assembly_validation.cc",
    "/toolchain/cupidc_frontend_attributes.cc",
    "/toolchain/cupidc_frontend_bindings.cc",
    "/toolchain/cupidc_frontend_composite.cc",
    "/toolchain/cupidc_frontend_constant_expression.cc",
    "/toolchain/cupidc_frontend_conversions.cc",
    "/toolchain/cupidc_frontend_declarations.cc",
    "/toolchain/cupidc_frontend_declarators.cc",
    "/toolchain/cupidc_frontend_definitions.cc",
    "/toolchain/cupidc_frontend_floating_constants.cc",
    "/toolchain/cupidc_frontend_initializers.cc",
    "/toolchain/cupidc_frontend_layout_queries.cc",
    "/toolchain/cupidc_frontend_literals.cc",
    "/toolchain/cupidc_frontend_operators.cc",
    "/toolchain/cupidc_frontend_postfix.cc",
    "/toolchain/cupidc_frontend_publish.cc",
    "/toolchain/cupidc_frontend_statements.cc",
    "/toolchain/cupidc_frontend_static_values.cc",
    "/toolchain/cupidc_frontend_syntax_nodes.cc",
    "/toolchain/cupidc_frontend_types.cc",
    "/toolchain/cupidc_ir.cc",
    "/toolchain/cupidc_ir_arithmetic.cc",
    "/toolchain/cupidc_ir_assembly.cc",
    "/toolchain/cupidc_ir_control.cc",
    "/toolchain/cupidc_ir_expressions.cc",
    "/toolchain/cupidc_ir_functions.cc",
    "/toolchain/cupidc_ir_initializers.cc",
    "/toolchain/cupidc_ir_stack.cc",
    "/toolchain/cupidc_ir_stores.cc",
    "/toolchain/cupidc_ir_types.cc",
    "/toolchain/cupidc_main.cc",
    "/toolchain/cupidc_pp.cc",
    "/toolchain/cupidc_pp_condition.cc",
    "/toolchain/cupidc_pp_directives.cc",
    "/toolchain/cupidc_pp_expand.cc",
    "/toolchain/cupidc_pp_lex.cc",
    "/toolchain/cupidc_type.cc",
    "/toolchain/cupiddis.cc",
    "/toolchain/cupiddis_order.cc",
    "/toolchain/cupiddis_policy.cc",
    "/toolchain/cupiddis_raw.cc",
    "/toolchain/cupiddis_render_code.cc",
    "/toolchain/cupiddis_render_metadata.cc",
    "/toolchain/cupiddis_main.cc",
    "/toolchain/cupidld.cc",
    "/toolchain/cupidld_main.cc",
    "/toolchain/cupidobj.cc",
    "/toolchain/cupidobj_main.cc",
    "/toolchain/iso_fixture_bundle.cc",
    "/toolchain/elf32.cc",
    "/toolchain/seed_manifest.cc",
    "/toolchain/seed_release.cc",
    "/toolchain/tests/hosted_i386_windows_runtime_contract.cc",
    "/toolchain/x86.cc",
    "/toolchain/x86_decode.cc",
    "/toolchain/x86_encode.cc",
    "/toolchain/path_encoding.cc",
    "/toolchain/fat16_stage.cc",
    "/toolchain/fat16_names.cc",
    "/toolchain/disk_image.cc",
    "/toolchain/cupidbuild_source_path.cc",
    "/toolchain/cupidbuild_source_file.cc",
    "/toolchain/cupidbuild_source_stage.cc",
    "/toolchain/cupidbuild_disk_integer.cc",
    "/toolchain/cupidbuild_disk_options.cc",
    "/toolchain/cupidbuild_disk_input_discovery.cc",
)
_C_PP_HOSTED_I386_GNU_CASES = (
    "/toolchain/hosted/i386-linux/runtime.cc",
    "/toolchain/hosted/i386-windows/runtime.cc",
    "/toolchain/tests/hosted_i386_runtime_contract.cc",
)
_C_PP_HOSTED_I386_WINDOWS_CASES = (
    "/toolchain/ctool_host.cc",
    "/toolchain/cupidbuild.cc",
    "/toolchain/cupidbuild_host.cc",
    "/toolchain/cupidbuild_main.cc",
    "/toolchain/cupidasm_main.cc",
    "/toolchain/cupidc_main.cc",
    "/toolchain/cupidld_main.cc",
    "/toolchain/cupidobj_main.cc",
    "/toolchain/hosted/i386-windows/publication_runtime.cc",
)
_C_PP_WINDOWS_UTF8_CASES = {
    "HOSTED_I386_WINDOWS_UTF8": ("/toolchain/hosted/i386-windows/windows_utf8.cc",),
    "HOSTED_I386_WINDOWS_PUBLICATION": (
        "/toolchain/hosted/i386-windows/windows_utf8.cc",
    ),
    "HOSTED_I386_WINDOWS_BUILD": ("/toolchain/hosted/i386-windows/windows_utf8.cc",),
    "HOSTED_I386_WINDOWS_UTF8_GNU": ("/toolchain/hosted/i386-windows/runtime.cc",),
}
_C_PP_WINDOWS_UTF8_MACROS = {
    "HOSTED_I386_WINDOWS_UTF8": (("__SIZEOF_POINTER__", "4"), ("_WIN32", "1")),
    "HOSTED_I386_WINDOWS_PUBLICATION": (
        ("__SIZEOF_POINTER__", "4"),
        ("_WIN32", "1"),
        ("CUPID_WINDOWS_PUBLICATION", "1"),
    ),
    "HOSTED_I386_WINDOWS_BUILD": (
        ("__SIZEOF_POINTER__", "4"),
        ("_WIN32", "1"),
        ("CUPID_WINDOWS_BUILD", "1"),
    ),
    "HOSTED_I386_WINDOWS_UTF8_GNU": (
        ("__SIZEOF_POINTER__", "4"),
        ("CUPID_WINDOWS_UTF8", "1"),
    ),
}
_C_PP_TOOLCHAIN_CONTRACT_CASES = (
    "/toolchain/hosted/sdk_stage_link.cc",
    "/kernel/lang/as_elf.cc",
    "/toolchain/tests/core_contract.cc",
    "/toolchain/tests/cupidasm_contract.cc",
    "/toolchain/tests/cupidasm_demos_contract.cc",
    "/toolchain/tests/cupidasm_kernel_elf_contract.cc",
    "/toolchain/tests/cupidc_frontend_contract.cc",
    "/toolchain/tests/cupidc_ir_contract.cc",
    *("/" + path for path in CUPIDC_OBJECT_TEST_INPUTS if path.endswith(".cc")),
    "/toolchain/tests/cupidc_object_contract.cc",
    "/toolchain/tests/cupidc_pp_contract.cc",
    "/toolchain/tests/cupidc_type_contract.cc",
    "/toolchain/tests/cupiddis/images_contract.cc",
    "/toolchain/tests/cupiddis/raw_contract.cc",
    "/toolchain/tests/cupiddis_contract.cc",
    "/toolchain/tests/cupidld_contract.cc",
    "/toolchain/tests/cupidobj_contract.cc",
    "/toolchain/tests/elf32_contract.cc",
    "/toolchain/tests/hosted_i386_windows_contract.cc",
    "/toolchain/tests/toolchain_manifest_contract.cc",
    "/toolchain/tests/user_syscall_abi_contract.cc",
    "/toolchain/tests/x86_contract.cc",
)
_C_PP_GENERATED_KERNEL_CASES = (
    "/kernel/cpu/ksyms_data.cc",
    "/kernel/util/bin_programs_gen.cc",
    "/kernel/util/demos_programs_gen.cc",
    "/kernel/util/docs_programs_gen.cc",
)
_C_PP_NON_ROOT_HEADERS = (
    "/src/apps/bin/fat16.h",
    "/src/apps/bin/notepad_ctxt.h",
    "/src/apps/bin/notepad_document.h",
    "/src/apps/bin/notepad_view.h",
    "/src/apps/bin/shell.h",
    "/src/apps/bin/ssh_channel.h",
    "/src/apps/bin/textfile.h",
)
_C_PP_DEFERRED_HOSTED_CASES: tuple[str, ...] = ()
_C_PP_HOSTED_BRIDGE_CASES = frozenset(
    {
        "/kernel/lang/as_elf.cc",
        "/toolchain/tests/cupidasm_kernel_elf_contract.cc",
    }
)


def _normalized_relative(root: Path, path: Path) -> str | None:
    try:
        return path.resolve().relative_to(root.resolve()).as_posix()
    except ValueError:
        return None


def _canonical_make_environment() -> dict[str, str]:
    environment = os.environ.copy()
    environment["LC_ALL"] = "C"
    return environment


def _run_make_database(root: Path, make: str, target: str) -> str:
    # GNU Make executes recipes containing $(MAKE) even under -n.  Replace the
    # recursive command while printing the database so a missing hosted Cupid
    # tool cannot append a nested Makefile database and overwrite this root's
    # `all` rule during parsing.  Recipes remain unexpanded in `-p` output.
    result = subprocess.run(
        [
            make,
            *CANONICAL_MAKE_VARIABLES,
            "MAKE=:",
            "--no-print-directory",
            "-prRn",
            target,
        ],
        cwd=root,
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
        env=_canonical_make_environment(),
    )
    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip()
        raise AuditError(
            f"GNU Make could not expand target {target!r}: {detail}"
        )
    return result.stdout


def _audit_python_make_variable() -> str:
    executable = str(Path(sys.executable).resolve())
    shell_word = (
        subprocess.list2cmdline([executable])
        if sys.platform == "win32"
        else shlex.quote(executable)
    )
    return f"PYTHON={shell_word}"


def _read_make_json_list(root: Path, make: str, target: str) -> list[str]:
    result = subprocess.run(
        [
            make,
            *CANONICAL_MAKE_VARIABLES,
            _audit_python_make_variable(),
            "--no-print-directory",
            "-s",
            target,
        ],
        cwd=root,
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
        env=_canonical_make_environment(),
    )
    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip()
        raise AuditError(f"GNU Make target {target!r} failed: {detail}")
    for line in reversed(result.stdout.splitlines()):
        try:
            value = json.loads(line)
        except json.JSONDecodeError:
            continue
        if isinstance(value, list) and all(
            isinstance(item, str) for item in value
        ):
            return value
    raise AuditError(
        f"GNU Make target {target!r} did not emit a JSON string list"
    )


def _declared_includes(
    path: Path, language: str, display_path: str | None = None
) -> list[tuple[str, str]]:
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError as exc:
        raise AuditError(f"could not read source input {path}: {exc}") from exc
    if language == "assembly":
        return [
            (match.group(1), "assembly")
            for match in re.finditer(
                r'^\s*%include\s+["\']([^"\']+)["\']',
                text,
                flags=re.MULTILINE | re.IGNORECASE,
            )
        ]
    source_name = display_path or path.as_posix()
    includes: list[tuple[str, str]] = []
    for directive in preprocessing.include_directives(text, source_name):
        if directive.kind == "pp_tokens":
            preprocessing.reject_pp_token_include(source_name, directive)
        if directive.spelling is None:
            raise AuditError(
                f"{source_name}:{directive.line}: include spelling is absent"
            )
        includes.append((directive.spelling, directive.kind))
    return includes


def _make_include_configuration(root: Path) -> tuple[list[str], list[str]]:
    makefile = root / "Makefile"
    if not makefile.is_file():
        return [], []
    text = makefile.read_text(encoding="utf-8", errors="replace")
    logical_text = re.sub(r"\\\r?\n", " ", text)
    include_paths: list[str] = []
    forced_includes: list[str] = []
    for match in re.finditer(r"(?:^|[\s=])-I\s*([^\s]+)", logical_text):
        value = match.group(1).strip("\"'").replace("\\", "/")
        value = re.sub(r"^\./", "", value)
        if "$" not in value and value not in include_paths:
            include_paths.append(value)
    for match in re.finditer(r"(?:^|[\s=])-include\s+([^\s]+)", logical_text):
        value = match.group(1).strip("\"'").replace("\\", "/")
        value = re.sub(r"^\./", "", value)
        if "$" not in value and value not in forced_includes:
            forced_includes.append(value)
    return include_paths, forced_includes


def _read_evaluated_make_variables(
    root: Path,
    make: str,
    variables: tuple[str, ...],
    *,
    make_variables: tuple[str, ...] = (),
) -> dict[str, str]:
    target = "__cupid_audit_profile_values__"
    value_names = [
        f"__CUPID_AUDIT_VALUE_{index}" for index in range(len(variables))
    ]
    origin_names = [
        f"__CUPID_AUDIT_ORIGIN_{index}" for index in range(len(variables))
    ]
    overlay_lines = []
    for index, variable in enumerate(variables):
        overlay_lines.append(f"{value_names[index]} := $({variable})")
        overlay_lines.append(f"{origin_names[index]} := $(origin {variable})")
    overlay_lines.extend((f".PHONY: {target}", f"{target}:", ""))
    result = subprocess.run(
        [
            make,
            *CANONICAL_MAKE_VARIABLES,
            *make_variables,
            "MAKE=:",
            "--no-print-directory",
            "-prRn",
            "-f",
            "Makefile",
            "-f",
            "-",
            target,
        ],
        cwd=root,
        input="\n".join(overlay_lines),
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
        env=_canonical_make_environment(),
    )
    if result.returncode != 0:
        detail = result.stderr.strip() or result.stdout.strip()
        raise AuditError(
            f"GNU Make could not evaluate CupidC profile variables in {root}: {detail}"
        )
    wanted = set(value_names) | set(origin_names)
    evaluated: dict[str, str] = {}
    assignment_pattern = re.compile(
        r"^(__CUPID_AUDIT_(?:VALUE|ORIGIN)_[0-9]+)\s*:=\s?(.*)$"
    )
    for line in result.stdout.splitlines():
        match = assignment_pattern.match(line)
        if match is not None and match.group(1) in wanted:
            evaluated[match.group(1)] = match.group(2)
    missing = sorted(wanted - set(evaluated))
    if missing:
        raise AuditError(
            f"GNU Make omitted CupidC profile sentinel(s): {missing!r}"
        )
    values: dict[str, str] = {}
    for index, variable in enumerate(variables):
        if evaluated[origin_names[index]] == "undefined":
            raise AuditError(
                f"missing Make variable in CupidC preprocessing profile: {variable}"
            )
        values[variable] = evaluated[value_names[index]]
    return values


# These input sets postdate the release seeds. The checked tools build
# a local publisher that knows their source and header lists.
LOCAL_KERNEL_SOURCES = {
    "drivers/ata.cc",
    "kernel/lang/cupidc_assignment.cc",
    "kernel/lang/cupidc_callbacks.cc",
    "kernel/lang/cupidc_calls.cc",
    "kernel/lang/cupidc_constants.cc",
    "kernel/lang/cupidc_declarations.cc",
    "kernel/lang/cupidc_expressions.cc",
    "kernel/lang/cupidc_functions.cc",
    "kernel/lang/cupidc_inline_asm.cc",
    "kernel/lang/cupidc_machine.cc",
    "kernel/lang/cupidc_parse.cc",
    "kernel/lang/cupidc_primary.cc",
    "kernel/lang/cupidc_statements.cc",
    "kernel/lang/cupidc_symbols.cc",
    "kernel/lang/cupidc_tokens.cc",
    "kernel/lang/cupidc_types.cc",
    "kernel/lang/cupidc.cc",
    "kernel/lang/cupidc_bindings.cc",
    "kernel/lang/cupidc_desktop.cc",
    "kernel/lang/shell.cc",
    "kernel/lang/shell_builtins.cc",
    "kernel/lang/shell_dispatch.cc",
    "toolchain/cupidasm.cc",
    "toolchain/cupidasm_elf.cc",
    "toolchain/cupidasm_expr.cc",
    "toolchain/cupidasm_layout.cc",
    "toolchain/cupidasm_lex.cc",
    "toolchain/cupidasm_parse.cc",
    "toolchain/cupidasm_raw.cc",
    "toolchain/cupiddis.cc",
    "toolchain/cupiddis_order.cc",
    "toolchain/cupiddis_policy.cc",
    "toolchain/cupiddis_raw.cc",
    "toolchain/cupiddis_render_code.cc",
    "toolchain/cupiddis_render_metadata.cc",
    "toolchain/x86.cc",
    "toolchain/x86_decode.cc",
    "toolchain/x86_encode.cc",
}


def _cupidbuild_kernel_compile_recipe(source: str) -> list[str]:
    output = str(Path(source).with_suffix(".o")).replace("\\", "/")
    publisher = ("$(KERNEL_PUBLISHER)" if source in LOCAL_KERNEL_SOURCES else
                 "$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX)")
    return [
        f"{publisher} compile-kernel \\",
        '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
        '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
        f"--source {source} --output {output}",
    ]


def _validate_cupidbuild_kernel_compile_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str]
) -> None:
    by_output = {transform.get("output"): transform for transform in transforms}
    for source, headers in kernel_inputs.KERNEL_INPUT_CLOSURES.items():
        output = str(Path(source).with_suffix(".o")).replace("\\", "/")
        transform = by_output.get(output)
        if transform is None:
            continue
        expected = {source, *headers, "Makefile", *seed_inputs}
        inputs = transform.get("inputs", [])
        if (
            transform.get("operation") != "compile_c_to_elf32_object"
            or transform.get("tools") != ["cupid_builder", "cupid_c_compiler"]
            or transform.get("recipe") != _cupidbuild_kernel_compile_recipe(source)
            or not isinstance(inputs, list)
            or set(inputs) != expected
            or len(inputs) != len(expected)
            or transform.get("order_only_inputs", []) != [
                *(["kernel-publisher"] if source in LOCAL_KERNEL_SOURCES else []),
                "build/bootstrap/doom-cupidc-inputs.json"
            ]
        ):
            raise AuditError(
                f"CupidBuild kernel compile delivery differs for {output}: "
                "expected the closed source, headers, seed, and fixed recipe"
            )



_CUPIDBUILD_DOOM_COMPAT_SOURCES = (
    'kernel/doom/dglibc.cc',
    'kernel/doom/doom_libc_stubs.cc',
    'kernel/doom/doomgeneric_cupidos.cc',
)
_CUPIDBUILD_DOOM_TREE_SOURCES = (
    'kernel/doom/i_sound_cupidos.cc',
    'kernel/doom/src/am_map.cc',
    'kernel/doom/src/d_event.cc',
    'kernel/doom/src/d_items.cc',
    'kernel/doom/src/d_iwad.cc',
    'kernel/doom/src/d_loop.cc',
    'kernel/doom/src/d_main.cc',
    'kernel/doom/src/d_mode.cc',
    'kernel/doom/src/d_net.cc',
    'kernel/doom/src/doomdef.cc',
    'kernel/doom/src/doomgeneric.cc',
    'kernel/doom/src/doomstat.cc',
    'kernel/doom/src/dstrings.cc',
    'kernel/doom/src/dummy.cc',
    'kernel/doom/src/f_finale.cc',
    'kernel/doom/src/f_wipe.cc',
    'kernel/doom/src/g_game.cc',
    'kernel/doom/src/gusconf.cc',
    'kernel/doom/src/hu_lib.cc',
    'kernel/doom/src/hu_stuff.cc',
    'kernel/doom/src/i_endoom.cc',
    'kernel/doom/src/i_input.cc',
    'kernel/doom/src/i_joystick.cc',
    'kernel/doom/src/i_scale.cc',
    'kernel/doom/src/i_system.cc',
    'kernel/doom/src/i_timer.cc',
    'kernel/doom/src/i_video.cc',
    'kernel/doom/src/icon.cc',
    'kernel/doom/src/info.cc',
    'kernel/doom/src/m_argv.cc',
    'kernel/doom/src/m_bbox.cc',
    'kernel/doom/src/m_cheat.cc',
    'kernel/doom/src/m_config.cc',
    'kernel/doom/src/m_controls.cc',
    'kernel/doom/src/m_fixed.cc',
    'kernel/doom/src/m_menu.cc',
    'kernel/doom/src/m_misc.cc',
    'kernel/doom/src/m_random.cc',
    'kernel/doom/src/p_ceilng.cc',
    'kernel/doom/src/p_doors.cc',
    'kernel/doom/src/p_enemy.cc',
    'kernel/doom/src/p_floor.cc',
    'kernel/doom/src/p_inter.cc',
    'kernel/doom/src/p_lights.cc',
    'kernel/doom/src/p_map.cc',
    'kernel/doom/src/p_maputl.cc',
    'kernel/doom/src/p_mobj.cc',
    'kernel/doom/src/p_plats.cc',
    'kernel/doom/src/p_pspr.cc',
    'kernel/doom/src/p_saveg.cc',
    'kernel/doom/src/p_setup.cc',
    'kernel/doom/src/p_sight.cc',
    'kernel/doom/src/p_spec.cc',
    'kernel/doom/src/p_switch.cc',
    'kernel/doom/src/p_telept.cc',
    'kernel/doom/src/p_tick.cc',
    'kernel/doom/src/p_user.cc',
    'kernel/doom/src/r_bsp.cc',
    'kernel/doom/src/r_data.cc',
    'kernel/doom/src/r_draw.cc',
    'kernel/doom/src/r_main.cc',
    'kernel/doom/src/r_plane.cc',
    'kernel/doom/src/r_segs.cc',
    'kernel/doom/src/r_sky.cc',
    'kernel/doom/src/r_things.cc',
    'kernel/doom/src/s_sound.cc',
    'kernel/doom/src/sha1.cc',
    'kernel/doom/src/sounds.cc',
    'kernel/doom/src/st_lib.cc',
    'kernel/doom/src/st_stuff.cc',
    'kernel/doom/src/statdump.cc',
    'kernel/doom/src/tables.cc',
    'kernel/doom/src/v_video.cc',
    'kernel/doom/src/w_checksum.cc',
    'kernel/doom/src/w_file.cc',
    'kernel/doom/src/w_file_stdc.cc',
    'kernel/doom/src/w_main.cc',
    'kernel/doom/src/w_wad.cc',
    'kernel/doom/src/wi_stuff.cc',
    'kernel/doom/src/z_zone.cc',
)


def _cupidbuild_doom_compile_recipe(source: str) -> list[str]:
    output = Path(source).with_suffix(".o").as_posix()
    source_argument = "$<" if source.startswith("kernel/doom/src/") else source
    output_argument = "$@" if source.startswith("kernel/doom/src/") else output
    return [
        "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
        "$(PRODUCTION_SEED_SUFFIX) compile-doom \\",
        '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
        '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
        f"--source {source_argument} --output {output_argument}",
    ]


def _validate_cupidbuild_doom_compile_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
    headers: list[str],
) -> None:
    by_output = {transform.get("output"): transform for transform in transforms}
    for source in (*_CUPIDBUILD_DOOM_COMPAT_SOURCES, *_CUPIDBUILD_DOOM_TREE_SOURCES):
        output = Path(source).with_suffix(".o").as_posix()
        transform = by_output.get(output)
        if transform is None:
            continue
        expected = {source, *headers, "Makefile", *seed_inputs,
                    "build/bootstrap/doom-cupidc-inputs.json"}
        inputs = transform.get("inputs", [])
        if (
            transform.get("operation") != "compile_c_to_elf32_object"
            or transform.get("tools") != ["cupid_builder", "cupid_c_compiler"]
            or transform.get("recipe") != _cupidbuild_doom_compile_recipe(source)
            or not isinstance(inputs, list)
            or set(inputs) != expected
            or len(inputs) != len(expected)
            or transform.get("order_only_inputs", [])
        ):
            raise AuditError(
                f"CupidBuild Doom compile delivery differs for {output}: "
                "expected the source, complete headers, seed, profile manifest, and fixed recipe"
            )

_CUPIDBUILD_GENERATED_SOURCES = (
    "kernel/util/bin_programs_gen.cc",
    "kernel/util/demos_programs_gen.cc",
    "kernel/util/docs_programs_gen.cc",
)

_CUPIDBUILD_USER_SOURCES = (
    "user/examples/cat.cc", "user/examples/hello.cc", "user/examples/ls.cc",
)


def _cupidbuild_user_compile_recipe() -> list[str]:
    return [
        '$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX) compile-user \\',
        '--seed-manifest $(CUPIDBUILD_USER_SEED_MANIFEST) --root .. \\',
        '--seed-release $(CUPIDBUILD_USER_SEED_RELEASE) \\',
        '--source user/$< --output user/$@',
    ]


def _validate_cupidbuild_user_compile_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    approved_outputs = {"user/build/" + Path(source).with_suffix(".o").name
                        for source in _CUPIDBUILD_USER_SOURCES}
    seen = set()
    for transform in transforms:
        output = transform.get("output")
        if (output not in approved_outputs
                and transform.get("operation") != "compile_c_to_elf32_object"):
            continue
        inputs = transform.get("inputs", [])
        source = _c_preprocessor_one_c_root(transform)
        expected = {source, "user/cupid.h", "user/Makefile", *seed_inputs}
        if (source not in _CUPIDBUILD_USER_SOURCES
                or output != "user/build/" + Path(source).with_suffix(".o").name
                or output in seen
                or transform.get("operation") != "compile_c_to_elf32_object"
                or transform.get("tools") != ["cupid_builder", "cupid_c_compiler"]
                or transform.get("recipe") != _cupidbuild_user_compile_recipe()
                or not isinstance(inputs, list) or set(inputs) != expected
                or len(inputs) != len(expected)
                or transform.get("order_only_inputs", []) != ["user/test-syscall-abi"]):
            raise AuditError(f"CupidBuild user compile delivery differs for {output}")
        seen.add(output)


def _cupidbuild_user_link_recipe() -> list[str]:
    return [
        '$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX) link-user \\',
        '--seed-manifest $(CUPIDBUILD_USER_SEED_MANIFEST) --root .. \\',
        '--seed-release $(CUPIDBUILD_USER_SEED_RELEASE) \\',
        '--source user/$< --output user/$@',
    ]


def _validate_cupidbuild_user_link_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    approved_outputs = {"user/build/" + Path(source).stem for source in _CUPIDBUILD_USER_SOURCES}
    seen = set()
    for transform in transforms:
        output = transform.get("output")
        if output not in approved_outputs:
            if transform.get("operation") == "link_elf32_executable":
                raise AuditError(f"Unapproved CupidBuild user link delivery: {output}")
            continue
        inputs = transform.get("inputs", [])
        expected = {output + ".o", "user/Makefile", *seed_inputs}
        if (output in seen or transform.get("operation") != "link_elf32_executable"
                or transform.get("tools") != ["cupid_builder", "cupid_disassembler", "cupid_linker"]
                or transform.get("recipe") != _cupidbuild_user_link_recipe()
                or not isinstance(inputs, list) or set(inputs) != expected
                or len(inputs) != len(expected) or transform.get("order_only_inputs", [])):
            raise AuditError(f"CupidBuild user link delivery differs for {output}")
        seen.add(output)
    if seen != approved_outputs:
        raise AuditError("CupidBuild user link delivery is missing an approved program")


def _validate_cupidbuild_root_release_context(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    if len(seed_inputs) != 8 or len(set(seed_inputs)) != 8:
        raise AuditError("CupidBuild root release context requires eight distinct content inputs")
    native = "$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX)"
    for transform in transforms:
        tokens = _recipe_tokens(transform.get("recipe", []))
        dispatcher = native
        if len(tokens) > 1 and tokens[1] == "compile-kernel" and any(
            source in LOCAL_KERNEL_SOURCES for source in transform.get("inputs", [])
        ):
            dispatcher = "$(KERNEL_PUBLISHER)"
        native_positions = [index for index, token in enumerate(tokens) if token == dispatcher]
        macro_runner = any(token in {"$(CUPIDOBJ)", "$(CUPIDOBJ_APPS)", "$(CUPIDLD)"} for token in tokens)
        seeded_verb = len(tokens) > 1 and tokens[1] in {
            "run", "assemble-bootloader", "assemble-smp-trampoline",
            "assemble-cupidasm-object", "assemble-iso-pattern", "embed-jpeg",
            "generate-ksyms", "flatten-kernel", "generate-profile-manifest",
            "compile-kernel", "compile-doom", "compile-production", "compile-user",
            "link-user", "validate-code", "verify-artifact-sizes", "publish-iso-fixture",
            "image",
        }
        inferred_builder = "cupid_builder" in transform.get("tools", [])
        literal_dispatcher = bool(tokens) and re.search(
            r"(?:^|[/\\])cupidbuild\.(?:exe|elf)$", tokens[0].strip("\"'").lower()
        ) is not None
        if not (native_positions or macro_runner or seeded_verb or inferred_builder or literal_dispatcher):
            continue
        if native_positions or seeded_verb or literal_dispatcher or (inferred_builder and not macro_runner):
            if native_positions != [0] or len(tokens) < 2:
                raise AuditError("CupidBuild root recipe has an unapproved dispatcher position")
            # This independent verifier selects the fixed root release inside
            # its unchanged API. Its existing complete trust-unit gate applies.
            if tokens[1] == "verify-artifact-sizes":
                continue
            context_options = (
                ("--seed-manifest", "$(PRODUCTION_SEED_MANIFEST)"),
                ("--seed-release", "$(PRODUCTION_SEED_RELEASE)"),
                ("--root", '"$(CURDIR)"'),
            )
            if tokens[1] == "publish-iso-fixture":
                if tokens != _recipe_tokens(_ISO_IMAGE_RECIPE):
                    raise AuditError("CupidBuild ISO root recipe differs from its selected paired context")
                context_options = ()
            for option, selected in context_options:
                positions = [index for index, token in enumerate(tokens) if token == option]
                if (len(positions) != 1 or positions[0] + 1 >= len(tokens)
                        or tokens[positions[0] + 1] != selected
                        or ("--" in tokens and positions[0] >= tokens.index("--"))):
                    raise AuditError(f"CupidBuild root recipe differs from selected {option} context")
        # Macro argv is checked separately by the exact root binding gate.
        # Every selected seed/release is a content input, never a scheduling edge.
        inputs = transform.get("inputs", [])
        order_only = transform.get("order_only_inputs", [])
        if (not isinstance(inputs, list) or not isinstance(order_only, list)
                or any(inputs.count(path) != 1 or path in order_only for path in seed_inputs)):
            raise AuditError("CupidBuild root delivery lost a distinct seed/release content edge")


def _validate_cupidbuild_root_seed_make_binding(root: Path, make: str) -> list[str]:
    values = _read_evaluated_make_variables(root, make, (
        "PRODUCTION_SEED_MANIFEST", "PRODUCTION_SEED_RELEASE", "PRODUCTION_SEED_DIRECTORY",
        "PRODUCTION_SEED_SUFFIX", "PRODUCTION_SEED_INPUTS", "KERNEL_PUBLISHER", "CUPIDOBJ", "CUPIDOBJ_APPS", "CUPIDLD",
    ))
    manifest = values["PRODUCTION_SEED_MANIFEST"]
    release = values["PRODUCTION_SEED_RELEASE"]
    directory = posixpath.dirname(manifest) + "/"
    suffix = values["PRODUCTION_SEED_SUFFIX"]
    expected = [manifest, release, *[directory + name + "." + suffix for name in
                ("cupidasm", "cupidc", "cupiddis", "cupidld", "cupidobj", "cupidbuild")]]
    if values["KERNEL_PUBLISHER"] != "build/host-i386-windows/cupidbuild.exe":
        raise AuditError("Unexpected kernel publisher path")
    if (not manifest or not release or suffix != "exe"
            or values["PRODUCTION_SEED_DIRECTORY"] != directory
            or len(expected) != len(set(expected))
            or values["PRODUCTION_SEED_INPUTS"].split() != expected):
        raise AuditError("CupidBuild root Make binding differs from the checked release cohort")
    for variable, tool in (("CUPIDOBJ", "cupidobj"), ("CUPIDOBJ_APPS", "cupidobj"), ("CUPIDLD", "cupidld")):
        apps = variable == "CUPIDOBJ_APPS"
        command = [
            directory + "cupidbuild." + suffix, "run",
            "--seed-manifest", (root / manifest).as_posix() if apps else manifest,
            "--seed-release", (root / release).as_posix() if apps else release,
            "--root", (root / "src/apps").as_posix() if apps else root.as_posix(),
            "--tool", tool, "--",
        ]
        try:
            actual = shlex.split(values[variable])
        except ValueError as error:
            raise AuditError(f"CupidBuild root {variable} binding cannot be tokenized: {error}") from error
        if actual != command:
            raise AuditError(f"CupidBuild root {variable} binding differs from the selected release")
    return expected


def _validate_cupidbuild_user_make_binding(root: Path, make: str) -> list[str]:
    values = _read_evaluated_make_variables(root / "user", make, (
        "PRODUCTION_SEED_MANIFEST", "PRODUCTION_SEED_RELEASE", "PRODUCTION_SEED_DIRECTORY",
        "PRODUCTION_SEED_SUFFIX", "CHECKED_SEED_INPUTS", "CUPIDBUILD_USER_COMPILE_INPUTS",
        "CUPIDBUILD_USER_SEED_MANIFEST", "CUPIDBUILD_USER_SEED_RELEASE",
        "USER_SYSCALL_ABI_INPUTS",
    ))
    manifest = values["PRODUCTION_SEED_MANIFEST"]
    release = values["PRODUCTION_SEED_RELEASE"]
    directory = posixpath.dirname(manifest) + "/"
    expected = [manifest, release, *[directory + name + ".exe" for name in
                ("cupidasm", "cupidc", "cupiddis", "cupidld", "cupidobj", "cupidbuild")]]
    if (not manifest or not release or len(expected) != len(set(expected))
            or values["PRODUCTION_SEED_SUFFIX"] != "exe"
            or values["PRODUCTION_SEED_DIRECTORY"] != directory
            or values["CUPIDBUILD_USER_SEED_MANIFEST"] != posixpath.normpath("user/" + manifest)
            or values["CUPIDBUILD_USER_SEED_RELEASE"] != posixpath.normpath("user/" + release)
            or values["CHECKED_SEED_INPUTS"].split() != expected
            or values["CUPIDBUILD_USER_COMPILE_INPUTS"].split() != expected
            or values["USER_SYSCALL_ABI_INPUTS"].split() != sorted({
                *expected,
                *(posixpath.relpath(path, "user") for path in USER_SYSCALL_ABI_SOURCE_INPUTS),
            })):
        raise AuditError("CupidBuild user Make binding differs from the checked release cohort")
    return [posixpath.normpath("user/" + path) for path in expected]


def _cupidbuild_generated_compile_recipe(source: str) -> list[str]:
    return [
        "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
        "$(PRODUCTION_SEED_SUFFIX) compile-production \\",
        '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
        '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
        "--source $< --output $@",
    ]


def _validate_cupidbuild_generated_compile_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    by_output = {transform.get("output"): transform for transform in transforms}
    for source in _CUPIDBUILD_GENERATED_SOURCES:
        output = Path(source).with_suffix(".o").as_posix()
        transform = by_output.get(output)
        if transform is None:
            continue
        expected = {source, "drivers/serial.h", "kernel/core/types.h",
                    "kernel/fs/homefs.h", "kernel/fs/ramfs.h", "kernel/fs/vfs.h", "Makefile",
                    "tools/cupidc_production_compile.py", "tools/cupidc_kernel_compile.py",
                    "tools/cupidc_kernel_inputs.py", "tools/cupidc_i386_object.py",
                    "tools/native_user_toolchain.py", "tools/bootstrap_toolchain.py",
                    *seed_inputs}
        inputs = transform.get("inputs", [])
        if (transform.get("operation") != "compile_c_to_elf32_object"
                or transform.get("tools") != ["cupid_builder", "cupid_c_compiler"]
                or transform.get("recipe") != _cupidbuild_generated_compile_recipe(source)
                or not isinstance(inputs, list) or set(inputs) != expected
                or len(inputs) != len(expected)
                or transform.get("order_only_inputs", [])
                != ["build/bootstrap/doom-cupidc-inputs.json"]):
            raise AuditError(f"CupidBuild generated compile delivery differs for {output}")


def _validate_cupidc_kernel_compile_make_binding(
    root: Path,
    make: str,
    transforms: list[dict[str, object]],
) -> None:
    if not any(
        any("$(CUPIDC_KERNEL_COMPILE)" in line
            for line in transform.get("recipe", []))
        for transform in transforms
    ):
        return

    values = _read_evaluated_make_variables(
        root,
        make,
        (
            "PYTHON",
            "CUPIDC_KERNEL_COMPILE",
            "PRODUCTION_SEED_MANIFEST",
        ),
    )
    try:
        python_tokens = shlex.split(values["PYTHON"])
        wrapper_tokens = shlex.split(values["CUPIDC_KERNEL_COMPILE"])
    except ValueError as error:
        raise AuditError(
            f"CupidC kernel wrapper Make binding cannot be tokenized: {error}"
        ) from error
    if not python_tokens:
        raise AuditError("CupidC kernel wrapper has an empty PYTHON binding")

    executable = Path(python_tokens[0].replace("\\", "/")).name.lower()
    if executable.endswith(".exe"):
        executable = executable[:-4]
    if (
        re.fullmatch(r"(?:py|python(?:[0-9]+(?:\.[0-9]+)*)?)", executable)
        is None
    ):
        raise AuditError(
            "CupidC kernel wrapper PYTHON binding is not a Python launcher: "
            f"{python_tokens[0]!r}"
        )
    if len(python_tokens) != 1:
        raise AuditError(
            "CupidC kernel wrapper PYTHON binding must contain only the "
            f"Python launcher: found {python_tokens!r}"
        )

    expected = [
        python_tokens[0],
        "tools/cupidc_kernel_compile.py",
        "--root",
        ".",
        "--manifest",
        values["PRODUCTION_SEED_MANIFEST"],
    ]
    if wrapper_tokens != expected:
        raise AuditError(
            "CupidC kernel wrapper Make binding differs from the checked "
            f"command: expected {expected!r}, found {wrapper_tokens!r}"
        )


def _python_make_tokens(value: str, label: str) -> list[str]:
    try:
        tokens = shlex.split(value)
    except ValueError as error:
        raise AuditError(f"{label} cannot be tokenized: {error}") from error
    if len(tokens) != 1:
        raise AuditError(
            f"{label} must contain only a Python launcher: {tokens!r}"
        )
    executable = Path(tokens[0].replace("\\", "/")).name.lower()
    if executable.endswith(".exe"):
        executable = executable[:-4]
    if (
        re.fullmatch(r"(?:py|python(?:[0-9]+(?:\.[0-9]+)*)?)", executable)
        is None
    ):
        raise AuditError(f"{label} is not a Python launcher: {tokens[0]!r}")
    return tokens


def _validate_cupidc_production_make_bindings(
    root: Path,
    make: str,
    models: list[BuildModel],
) -> None:
    for model in models:
        recipe_text = "\n".join(
            line
            for transform in model.transforms
            for line in transform.get("recipe", [])
            if isinstance(line, str)
        )
        uses_compile = "$(CUPIDC_PRODUCTION_COMPILE)" in recipe_text
        uses_link = "$(CUPIDLD_USER_LINK)" in recipe_text
        if not uses_compile and not uses_link:
            continue
        make_root = root if model.directory == "." else root / model.directory
        variables = ["PYTHON", "PRODUCTION_SEED_MANIFEST"]
        if uses_compile:
            variables.append("CUPIDC_PRODUCTION_COMPILE")
        if uses_link:
            variables.append("CUPIDLD_USER_LINK")
        values = _read_evaluated_make_variables(
            make_root, make, tuple(variables)
        )
        python_tokens = _python_make_tokens(
            values["PYTHON"],
            f"CupidC production PYTHON binding in {model.directory}",
        )
        if model.directory == ".":
            expected_compile = [
                python_tokens[0],
                "tools/cupidc_production_compile.py",
                "--root",
                ".",
                "--cohort",
                "generated-install",
                "--manifest",
                values["PRODUCTION_SEED_MANIFEST"],
            ]
            if uses_link:
                raise AuditError(
                    "checked user linker may not run from the root build"
                )
        elif model.directory == "user":
            expected_compile = [
                python_tokens[0],
                "../tools/cupidc_production_compile.py",
                "--root",
                "..",
                "--cohort",
                "user",
                "--manifest",
                values["PRODUCTION_SEED_MANIFEST"],
            ]
        else:
            raise AuditError(
                "CupidC production wrapper is bound in an unsupported "
                f"Make root: {model.directory}"
            )
        if uses_compile:
            try:
                actual_compile = shlex.split(
                    values["CUPIDC_PRODUCTION_COMPILE"]
                )
            except ValueError as error:
                raise AuditError(
                    f"CupidC production wrapper binding cannot be tokenized: {error}"
                ) from error
            if actual_compile != expected_compile:
                raise AuditError(
                    "CupidC production wrapper binding differs from the "
                    f"checked command in {model.directory}: "
                    f"expected={expected_compile!r}, "
                    f"actual={actual_compile!r}"
                )
        if uses_link:
            if model.directory != "user":
                raise AuditError(
                    "checked user linker is outside the user build"
                )
            expected_link = [
                python_tokens[0],
                "../tools/cupidld_user_link.py",
                "--root",
                "..",
                "--manifest",
                values["PRODUCTION_SEED_MANIFEST"],
            ]
            try:
                actual_link = shlex.split(values["CUPIDLD_USER_LINK"])
            except ValueError as error:
                raise AuditError(
                    f"CupidLD user wrapper binding cannot be tokenized: {error}"
                ) from error
            if actual_link != expected_link:
                raise AuditError(
                    "CupidLD user wrapper binding differs from the checked "
                    f"command: expected={expected_link!r}, "
                    f"actual={actual_link!r}"
                )


def _validate_sdk_verifier_make_binding(root: Path, make: str) -> None:
    values = _read_evaluated_make_variables(root, make, (
        "TOOLCHAIN_MANIFEST_CONTRACT",
        "TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST",
        "TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX",
        "CONTRACT_DIR",
    ))
    folder = posixpath.dirname(values["TOOLCHAIN_MANIFEST_EXECUTION_MANIFEST"])
    suffix = values["TOOLCHAIN_MANIFEST_EXECUTION_SUFFIX"]
    expected = [
        ":", "-C", "..", "-f", "bootstrap/host/Makefile", "publisher", "&&",
        f"../build/host-{posixpath.basename(folder)}/cupidbuild.{suffix}", "verify-sdk",
        "--root", root.parent.resolve().as_posix(), "--output", "toolchain/" + values["CONTRACT_DIR"],
        "--seed-release", "bootstrap/seeds/release.json",
    ]
    try:
        actual = shlex.split(values["TOOLCHAIN_MANIFEST_CONTRACT"])
    except ValueError as error:
        raise AuditError(f"Toolchain SDK verifier command cannot be tokenized: {error}") from error
    if actual != expected:
        raise AuditError(f"Toolchain SDK verifier command differs: expected={expected!r}, actual={actual!r}")


def _make_preprocessor_flags(
    expanded: str, variable: str
) -> tuple[list[str], list[str], dict[str, str], set[str]]:
    if "$(" in expanded or "${" in expanded:
        raise AuditError(
            f"unmodeled Make reference/function remains in CupidC profile "
            f"{variable}: {expanded!r}"
        )
    try:
        tokens = shlex.split(expanded, posix=True)
    except ValueError as exc:
        raise AuditError(
            f"could not tokenize Make variable {variable}: {exc}"
        ) from exc
    include_paths: list[str] = []
    forced_includes: list[str] = []
    defines: dict[str, str] = {}
    flags: set[str] = set()
    index = 0
    while index < len(tokens):
        token = tokens[index]
        flags.add(token)
        if token == "-I":
            index += 1
            if index >= len(tokens):
                raise AuditError(
                    f"missing -I operand in Make variable {variable}"
                )
            include_paths.append(tokens[index])
        elif token.startswith("-I") and len(token) > 2:
            include_paths.append(token[2:])
        elif token == "-include":
            index += 1
            if index >= len(tokens):
                raise AuditError(
                    f"missing -include operand in Make variable {variable}"
                )
            forced_includes.append(tokens[index])
        elif token == "-D":
            index += 1
            if index >= len(tokens):
                raise AuditError(
                    f"missing -D operand in Make variable {variable}"
                )
            definition = tokens[index]
            macro_name, separator, replacement = definition.partition("=")
            defines[macro_name] = replacement if separator else "1"
        elif token.startswith("-D") and len(token) > 2:
            macro_name, separator, replacement = token[2:].partition("=")
            defines[macro_name] = replacement if separator else "1"
        index += 1
    return include_paths, forced_includes, defines, flags


def _make_flag_logical_path(directory: str, path: str) -> str:
    normalized = path.replace("\\", "/")
    if "$" in normalized or re.match(r"^[A-Za-z]:/", normalized):
        raise AuditError(
            f"non-logical Make path in CupidC preprocessing profile: {path!r}"
        )
    if normalized.startswith("/"):
        relative = normalized[1:]
    else:
        relative = posixpath.normpath(
            normalized
            if directory == "."
            else posixpath.join(directory, normalized)
        )
    if relative in {"", ".", ".."} or relative.startswith("../"):
        raise AuditError(
            f"Make path escapes CupidC preprocessing profile: {path!r}"
        )
    if relative.startswith("./"):
        relative = relative[2:]
    return f"/{relative}"


def _resolve_include(
    root: Path,
    source_path: Path,
    include: str,
    kind: str,
    include_paths: list[str],
) -> str | None:
    if include.startswith("/lib/cupidc/") and source_path.is_relative_to(root / "src/apps/bin"):
        subdir, _, name = include.removeprefix("/lib/cupidc/").partition("/")
        if subdir in {"browser", "include", "notepad", "ssh"} and name and "/" not in name:
            relative = "src/apps/bin/" + ("browser/" if subdir == "browser" else "") + name
            if (root / relative).is_file() and _language(relative) is not None:
                return relative
        return None
    search_roots: list[Path] = []
    if kind in {"quoted", "assembly"}:
        search_roots.append(source_path.parent)
    search_roots.extend(root / path for path in include_paths)
    search_roots.append(root)
    for search_root in search_roots:
        candidate = search_root / include
        if not candidate.is_file():
            continue
        normalized = _normalized_relative(root, candidate)
        if normalized is not None and _language(normalized) is not None:
            return normalized
    return None


def _include_closure(
    root: Path,
    direct_sources: set[str],
    include_paths: list[str],
    opaque_sources: set[str] | None = None,
) -> dict[str, list[str]]:
    includes_by_source: dict[str, list[str]] = {}
    opaque_sources = opaque_sources or set()
    # Headers in one directory share the same search order for this model.
    # Keep the cache local so subsequent audits still see filesystem edits.
    resolutions: dict[tuple[Path, str, str], str | None] = {}
    pending = sorted(direct_sources)
    seen: set[str] = set()
    while pending:
        relative = pending.pop()
        if relative in seen:
            continue
        seen.add(relative)
        language = _language(relative)
        if language not in {"c", "cupid_c", "c_header", "assembly"}:
            continue
        if relative in opaque_sources:
            includes_by_source[relative] = []
            continue
        source_path = root / relative
        if not source_path.is_file():
            continue

        resolved: list[str] = []
        for include, kind in _declared_includes(
            source_path, language, relative
        ):
            key = (source_path.parent, include, kind)
            if key not in resolutions:
                resolutions[key] = _resolve_include(root, source_path, include, kind, include_paths)
            included_relative = resolutions[key]
            if (
                included_relative is None
                or _language(included_relative) is None
            ):
                continue
            resolved.append(included_relative)
            if included_relative not in seen:
                pending.append(included_relative)
        includes_by_source[relative] = sorted(set(resolved))
    return includes_by_source


def _checked_tool_runner_owner(command: str, tool: str) -> str | None:
    normalized = " ".join(command.replace("\\", "/").split())
    if (
        re.search(
            r"(?:^|\s)\S*cupidbuild\.(?:elf|exe)\s+run(?:\s|$)",
            normalized,
        )
        and f"--tool {tool} --" in normalized
    ):
        return "cupid_builder"
    if (
        "tools/bootstrap_toolchain.py" in normalized
        and f"--tool {tool} --" in normalized
    ):
        return "host_python"
    return None


def _cupidobj_runner_owner(command: str) -> str | None:
    return _checked_tool_runner_owner(command, "cupidobj")


def _tools_for_recipe(
    recipe: list[str],
    *,
    cupidobj_runner_owner: str | None = None,
    cupidld_runner_owner: str | None = None,
) -> list[str]:
    tokens = _recipe_tokens(recipe)
    joined = " ".join(tokens)
    tools = []
    if "--write-profile-input-manifest" in tokens:
        tools.append("cupid_object")
    for marker, tool in TOOL_MARKERS:
        if marker in joined and tool not in tools:
            tools.append(tool)
        if (
            marker in {"$(CUPIDOBJ)", "$(CUPIDOBJ_APPS)"}
            and marker in joined
            and cupidobj_runner_owner is not None
            and cupidobj_runner_owner not in tools
        ):
            tools.append(cupidobj_runner_owner)
        if (
            marker == "$(CUPIDLD)"
            and marker in joined
            and cupidld_runner_owner is not None
            and cupidld_runner_owner not in tools
        ):
            tools.append(cupidld_runner_owner)
    if recipe and not tools:
        return ["host_shell"]
    return tools


def _artifact_coverage_contract(
    root: Path,
    make: str,
    rules: dict[str, MakeRule],
    transforms: list[dict[str, object]],
) -> dict[str, object] | None:
    target = "print-bootstrap-artifacts"
    if target not in rules:
        return None
    declared = set(_read_make_json_list(root, make, target))
    linked_objects = {
        str(source)
        for transform in transforms
        if {"host_linker", "cupid_linker"}.intersection(transform["tools"])
        for source in transform["inputs"]
        if str(source).endswith(".o")
    }
    missing = sorted(linked_objects - declared)
    return {
        "status": "pass" if not missing else "fail",
        "declared_artifacts": len(declared),
        "linked_objects": len(linked_objects),
        "missing_link_inputs": missing,
    }


def _prefix_repo_path(directory: str, path: str) -> str:
    normalized = path.replace("\\", "/")
    if directory in {"", "."} or normalized.startswith("/"):
        return posixpath.normpath(normalized)
    if re.match(r"^[A-Za-z]:/", normalized):
        return normalized
    if normalized.startswith("./"):
        normalized = normalized[2:]
    return posixpath.normpath(f"{directory.rstrip('/')}/{normalized}")


def _operation_for_recipe(
    recipe: list[str],
    tools: list[str],
    output: str,
    c_object_operation: str,
    inputs: list[str],
) -> str:
    joined = " ".join(recipe).lower()
    tokens = {token.lower() for token in _recipe_tokens(recipe)}
    if "$(toolchain_manifest_contract)" in joined and tools == ["cupid_builder"]:
        return "verify_toolchain_manifest"
    if "verify-artifact-sizes" in tokens and tools == ["cupid_builder"]:
        return "verify_artifact_size_policy"
    if (
        "bootstrap/host/makefile sdk" in joined
        and tools == TOOLCHAIN_MANIFEST_BUILD_TOOLS
    ):
        return "generate_toolchain_manifest"
    if "cupid_object" in tools and "--write-profile-input-manifest" in (
        token.lower() for token in _recipe_tokens(recipe)
    ):
        return "generate_profile_manifest"
    if (
        "generate-profile-manifest" in tokens
        and "cupid_builder" in tools
        and "cupid_object" in tools
    ):
        return "generate_profile_manifest"
    if "hostbuild.py build-iso " in joined:
        return "package_iso9660_image"
    if "publish-iso-fixture" in tokens and tools == ["cupid_builder", "cupid_object"]:
        return "package_iso9660_image"
    if "hostbuild.py image " in joined or (
        "image" in tokens and tools == ["cupid_builder", "cupid_object"]
    ):
        return "package_disk_image"
    if (
        "flatten-kernel" in tokens
        and "--output" in tokens
        and "cupid_builder" in tools
        and "cupid_disassembler" in tools
        and "cupid_object" in tools
    ):
        return "extract_raw_binary"
    if (
        "hostbuild.py validate-code " in joined
        and "--output" in _recipe_tokens(recipe)
        and "cupid_disassembler" in tools
        and "cupid_object" in tools
    ):
        return "extract_raw_binary"
    if (
        any(
            operation in tokens
            for operation in (
                "assemble-bootloader",
                "assemble-smp-trampoline",
                "assemble-iso-pattern",
            )
        )
        and "cupid_assembler" in tools
        and "cupid_disassembler" in tools
    ):
        return "assemble_flat_binary"
    if (
        (
            "hostbuild.py assemble-cupidasm-object " in joined
            or "cupidbuild.$(production_seed_suffix) assemble-cupidasm-object "
            in joined
        )
        and "cupid_assembler" in tools
        and "cupid_disassembler" in tools
    ):
        return "assemble_elf32_relocatable"
    if (
        "gen-big" in joined
        and "--seed-manifest" in joined
        and "cupid_assembler" in tools
    ):
        return "assemble_flat_binary"
    if (
        "mksyms" in tokens or "generate-ksyms" in tokens
    ) and "cupid_object" in tools:
        return "generate_ksyms_source"
    if posixpath.basename(
        output.replace("\\", "/")
    ) == "test-syscall-abi" and (
        ("verify-user-abi" in tokens and tools == ["cupid_builder"])
        or any(
            posixpath.normpath(path.replace("\\", "/")).endswith(
                "tools/user_syscall_abi.py"
            )
            for path in inputs
        )
    ):
        return "verify_user_syscall_abi"
    if "host_c_compiler" in tools or "cupid_c_compiler" in tools:
        if output.lower().endswith((".o", ".obj")) or re.search(
            r"(?:^|\s)-c(?:\s|$)", joined
        ):
            return c_object_operation
        return "compile_and_link_host_executable"
    if "nasm" in tools or "cupid_assembler" in tools:
        if re.search(r"(?:^|\s)-f\s+bin(?:\s|$)", joined):
            return "assemble_flat_binary"
        if re.search(r"(?:^|\s)-f\s+elf32(?:\s|$)", joined):
            return "assemble_elf32_relocatable"
        return "assemble"
    if "host_linker" in tools or "cupid_linker" in tools:
        return "link_elf32_executable"
    if "host_object_copy" in tools or "cupid_object" in tools:
        install_source_command = re.compile(
            r"^[@+-]*\$\(cupidobj(?:_apps)?\)\s+install-source(?:\s|$)"
        )
        if any(
            install_source_command.search(command.strip().lower())
            for command in recipe
        ):
            return "generate_install_source"
        if re.search(r"(?:^|\s)wrap-text(?:\s|$)", joined):
            return "wrap_text_as_elf32_relocatable"
        if (
            ("-i binary" in joined and "-o elf32-i386" in joined)
            or re.search(r"(?:^|\s)wrap(?:\s|$)", joined)
            or re.search(r"(?:^|\s)embed-jpeg(?:\s|$)", joined)
        ):
            return "wrap_binary_as_elf32_relocatable"
        if re.search(r"(?:^|\s)-o\s+binary(?:\s|$)", joined) or re.search(
            r"(?:^|\s)flat(?:\s|$)", joined
        ):
            return "extract_raw_binary"
        return "transform_object"
    if "host_python" in tools:
        if " mksyms " in joined or (
            " gen-" in joined and output.lower().endswith((".c", ".cc"))
        ):
            return "generate_c_source"
        if " gen-" in joined:
            return "generate_binary_fixture"
        return "host_orchestration"
    if "make" in tools:
        return "recursive_make"
    return "host_command"


def _build_transforms(
    directory: str,
    reachable: set[str],
    rules: dict[str, MakeRule],
    *,
    cupidobj_runner_owner: str | None = None,
    cupidld_runner_owner: str | None = None,
) -> list[dict[str, object]]:
    transforms = []
    host_object_outputs = {
        prerequisite
        for local_output in reachable
        if "host_c_compiler"
        in _tools_for_recipe(
            rules[local_output].recipe,
            cupidobj_runner_owner=cupidobj_runner_owner,
            cupidld_runner_owner=cupidld_runner_owner,
        )
        and not local_output.lower().endswith((".o", ".obj"))
        and not re.search(
            r"(?:^|\s)-c(?:\s|$)",
            " ".join(rules[local_output].recipe).lower(),
        )
        for prerequisite in rules[local_output].prerequisites
        if prerequisite.lower().endswith((".o", ".obj"))
    }
    for local_output in sorted(reachable):
        rule = rules[local_output]
        if not rule.recipe:
            continue
        tools = _tools_for_recipe(
            rule.recipe,
            cupidobj_runner_owner=cupidobj_runner_owner,
            cupidld_runner_owner=cupidld_runner_owner,
        )
        transforms.append(
            {
                "output": _prefix_repo_path(directory, local_output),
                "inputs": [
                    _prefix_repo_path(directory, item)
                    for item in dict.fromkeys(rule.prerequisites)
                ],
                **(
                    {"order_only_inputs": [
                        _prefix_repo_path(directory, item)
                        for item in dict.fromkeys(rule.order_only_prerequisites)
                    ]}
                    if rule.order_only_prerequisites else {}
                ),
                "tools": tools,
                "operation": _operation_for_recipe(
                    rule.recipe,
                    tools,
                    local_output,
                    (
                        "compile_c_to_host_object"
                        if local_output in host_object_outputs
                        else "compile_c_to_elf32_object"
                    ),
                    rule.prerequisites,
                ),
                "recipe": rule.recipe,
            }
        )
    return transforms


def _collect_build_model(
    root: Path,
    make: str,
    target: str,
    directory: str,
) -> BuildModel:
    normalized_directory = directory.replace("\\", "/").strip("/") or "."
    build_root = (
        root if normalized_directory == "." else root / normalized_directory
    )
    if not (build_root / "Makefile").is_file():
        raise AuditError(
            f"supplemental build directory has no Makefile: {normalized_directory}"
        )

    database = _run_make_database(build_root, make, target)
    rules = _parse_make_rules(database)
    reachable = _reachable_rules(rules, target)
    graph_sources = {
        item
        for rule_target in reachable
        for item in [
            rule_target,
            *rules[rule_target].prerequisites,
            *rules[rule_target].order_only_prerequisites,
        ]
        if _language(item) is not None
    }
    generated_local = {
        item
        for item in graph_sources
        if item in rules and bool(rules[item].recipe)
    }
    direct_local = {
        item
        for item in graph_sources
        if (build_root / item).is_file() or item in generated_local
    }
    include_paths, forced_include_names = _make_include_configuration(
        build_root
    )
    forced_local: set[str] = set()
    for include in forced_include_names:
        resolved = _resolve_include(
            build_root,
            build_root / "Makefile",
            include,
            "angle",
            include_paths,
        )
        if resolved is not None:
            forced_local.add(resolved)
    includes_local = _include_closure(
        build_root,
        direct_local | forced_local,
        include_paths,
        generated_local,
    )
    cupidobj_runner_owner = None
    cupidld_runner_owner = None
    if any(
        "$(CUPIDOBJ)" in " ".join(_recipe_tokens(rules[item].recipe))
        for item in reachable
    ):
        cupidobj_command = _read_evaluated_make_variables(
            build_root,
            make,
            ("CUPIDOBJ",),
        )["CUPIDOBJ"]
        cupidobj_runner_owner = _cupidobj_runner_owner(cupidobj_command)
    if any(
        "$(CUPIDLD)" in " ".join(_recipe_tokens(rules[item].recipe))
        for item in reachable
    ):
        cupidld_command = _read_evaluated_make_variables(
            build_root,
            make,
            ("CUPIDLD",),
        )["CUPIDLD"]
        cupidld_runner_owner = _checked_tool_runner_owner(
            cupidld_command,
            "cupidld",
        )

    return BuildModel(
        directory=normalized_directory,
        root_target=target,
        rules=rules,
        reachable=reachable,
        direct_sources={
            _prefix_repo_path(normalized_directory, path)
            for path in direct_local
        },
        generated_sources={
            _prefix_repo_path(normalized_directory, path)
            for path in generated_local
        },
        forced_sources={
            _prefix_repo_path(normalized_directory, path)
            for path in forced_local
        },
        includes_by_source={
            _prefix_repo_path(normalized_directory, source): [
                _prefix_repo_path(normalized_directory, included)
                for included in includes
            ]
            for source, includes in includes_local.items()
        },
        include_search_paths=[
            _prefix_repo_path(normalized_directory, path)
            for path in include_paths
        ],
        transforms=_build_transforms(
            normalized_directory,
            reachable,
            rules,
            cupidobj_runner_owner=cupidobj_runner_owner,
            cupidld_runner_owner=cupidld_runner_owner,
        ),
    )


def _source_cohort(path: str, language: str | None, generated: bool) -> str:
    if generated:
        if path == "kernel/cpu/ksyms_data.cc":
            return "generated_symbol_table"
        return "generated_install_table"
    if path.startswith("user/examples/"):
        return "user_program"
    if path.startswith("user/"):
        return "user_runtime_interface"
    if path == "src/boot/boot.asm":
        return "boot_assembly"
    if path in {
        "src/kernel/cpu/isr.asm",
        "src/kernel/scheduler/context_switch.asm",
        "src/kernel/smp/smp_trampoline.S",
        "src/kernel/doom/raster_i386.asm",
    }:
        return "kernel_assembly"
    if path.startswith("demos/") and language == "assembly":
        return "cupid_asm_demo"
    if path.startswith("src/apps/bin/browser/") and language == "cupid_c":
        return "cupid_c_browser_fragment"
    if path.startswith("src/apps/bin/") and language == "cupid_c":
        return "cupid_c_program"
    if path.startswith("src/apps/bin/") and language == "c_header":
        return "cupid_c_runtime_header"
    if path.startswith("kernel/doom/src/"):
        return "vendored_doom"
    if path.startswith("kernel/doom/"):
        return "doom_port"
    basename = Path(path).name
    if path.startswith("toolchain/tests/"):
        return "toolchain_contract"
    if path.startswith("toolchain/") and basename.startswith("ctool_host"):
        return "toolchain_host_adapter"
    if path.startswith("toolchain/") and basename in {
        "cupiddis.cc",
        "cupiddis.h",
        "cupiddis_main.cc",
    }:
        return "cupiddis"
    if path.startswith("toolchain/") and basename in {
        "cupidasm.cc",
        "cupidasm.h",
        "cupidasm_main.cc",
    }:
        return "cupidasm"
    if path.startswith("toolchain/"):
        return "toolchain_core"
    if path.startswith("kernel/lang/") and basename.startswith("ctool_kernel"):
        return "toolchain_kernel_adapter"
    if path.startswith("kernel/lang/") and basename.startswith("cupidc"):
        return "cupidc"
    if path.startswith("kernel/lang/") and (
        basename in {"as.c", "as.cc", "as.h"} or basename.startswith("as_")
    ):
        return "cupidasm"
    if path.startswith("kernel/lang/") and basename in {
        "dis.c",
        "dis.cc",
        "dis.h",
    }:
        return "cupiddis"
    if path.startswith("drivers/"):
        return "driver"
    if path.startswith("kernel/"):
        parts = path.split("/")
        return f"kernel_{parts[1]}" if len(parts) > 2 else "kernel"
    return "project_source"


def _roadmap(
    sources: list[dict[str, object]],
    features: list[dict[str, object]],
) -> dict[str, object]:
    feature_by_id = {str(feature["id"]): feature for feature in features}
    sources_by_cohort: dict[str, list[str]] = collections.defaultdict(list)
    for source in sources:
        sources_by_cohort[str(source["cohort"])].append(str(source["path"]))

    definitions = [
        (
            "host_runnable_toolchain_core",
            "Establish a host-runnable shared Cupid Toolchain core",
            (
                "toolchain_core",
                "toolchain_host_adapter",
                "toolchain_kernel_adapter",
                "toolchain_contract",
                "cupidc",
                "cupidasm",
                "cupiddis",
            ),
            (),
            "The shared foundations cross hosted and kernel adapters; CupidDis and hosted CupidASM consume them, while CupidC and the CupidASM kernel adapter remain.",
        ),
        (
            "elf32_relocatable_interchange",
            "Emit and consume deterministic ELF32 relocatable objects",
            ("generated_install_table", "generated_symbol_table"),
            (
                "c.output.elf32_relocatable",
                "cupid_c.output.elf32_relocatable",
                "asm.output.elf32_relocatable",
            ),
            "Every compiled C unit and two kernel assembly units cross the ELF32 ET_REL seam.",
        ),
        (
            "shared_i386_abi_and_instruction_model",
            "Share one i386 ABI and instruction model",
            ("kernel_assembly",),
            (
                "c.extension.inline_assembly",
                "asm.instruction.",
                "asm.register.",
            ),
            "C code generation, assembly encoding, and disassembly exercise the same 16/32-bit machine domain.",
        ),
        (
            "cupiddis_object_inspection",
            "Make CupidDis inspect raw and ELF32 relocatable output",
            ("cupiddis",),
            ("asm.output.", "asm.relocation."),
            "Assembler migration needs independent sections, symbols, relocation, and instruction evidence.",
        ),
        (
            "cupidasm_source_controls_and_expressions",
            "Implement the active Cupid ASM directives and expression language",
            ("boot_assembly", "kernel_assembly", "cupid_asm_demo"),
            ("asm.directive.", "asm.expression.", "asm.preprocessor."),
            "BITS, ORG, data/reserve forms, times, includes, %define, and label arithmetic gate real sources.",
        ),
        (
            "cupidasm_encoding_and_raw_parity",
            "Reach byte parity for boot and trampoline binaries",
            ("boot_assembly", "kernel_assembly"),
            ("asm.addressing.", "asm.prefix.", "asm.output.flat_binary"),
            "Fixed boot offsets require complete 16/32-bit encoding and ModRM/SIB/address-size behavior.",
        ),
        (
            "cupidasm_symbols_and_relocations",
            "Emit ELF32 sections, symbols, and i386 relocations",
            ("kernel_assembly",),
            (
                "asm.directive.global",
                "asm.directive.extern",
                "asm.relocation.",
            ),
            "ISR and context-switch objects must interoperate with host- and CupidC-produced objects.",
        ),
        (
            "cupidc_preprocessor",
            "Implement the active C and Cupid C preprocessing contract",
            (),
            ("c.preprocessor.", "cupid_c.directive."),
            "Includes, forced headers, conditionals, macro rescanning, paste/stringify, and packing affect every C cohort.",
        ),
        (
            "cupidc_c11_types_initializers_and_abi",
            "Implement freestanding C11 type, initializer, and cdecl semantics",
            (),
            ("c.type.", "c.declarator.", "c.initializer.", "c.qualifier."),
            "Kernel and user sources require ILP32 layout, 64-bit arithmetic, callbacks, aggregates, and volatile semantics.",
        ),
        (
            "cupidc_platform_extensions",
            "Implement required GNU attributes and extended inline assembly",
            (),
            ("c.extension.attribute.", "c.extension.inline_assembly"),
            "Core platform and tool sources directly depend on attributes, constraints, clobbers, and privileged instructions.",
        ),
        (
            "cupidc_doom_compatibility",
            "Compile the complete Doom and compatibility cohort",
            ("doom_port", "vendored_doom"),
            (),
            "Vendored Doom adds relaxed diagnostics and legacy declaration/callback compatibility without weakening strict C mode.",
        ),
        (
            "cupid_mode_production_and_extensions",
            "Scale Cupid mode across embedded programs and browser fragments",
            ("cupid_c_program", "cupid_c_browser_fragment"),
            ("cupid_c.",),
            "Production-sized globals/includes come before demo-only class, allocation, register, and SIMD extensions.",
        ),
    ]

    capability_priorities = []
    for identifier, title, cohorts, feature_prefixes, rationale in definitions:
        cohort_paths = {
            path
            for cohort in cohorts
            for path in sources_by_cohort.get(cohort, [])
        }
        matched_features = sorted(
            feature_id
            for feature_id in feature_by_id
            if any(
                feature_id == prefix or feature_id.startswith(prefix)
                for prefix in feature_prefixes
            )
        )
        feature_paths = {
            str(path)
            for feature_id in matched_features
            for path in feature_by_id[feature_id]["files"]
        }
        evidence_paths = sorted(cohort_paths | feature_paths)
        if not evidence_paths and not matched_features:
            continue
        capability_priorities.append(
            {
                "rank": len(capability_priorities) + 1,
                "id": identifier,
                "title": title,
                "rationale": rationale,
                "cohorts": list(cohorts),
                "feature_ids": matched_features,
                "source_count": len(evidence_paths),
                "sample_sources": evidence_paths[:12],
            }
        )

    cohort_definitions = [
        (
            "toolchain_sources",
            (
                "toolchain_core",
                "toolchain_host_adapter",
                "toolchain_kernel_adapter",
                "toolchain_contract",
                "cupidc",
                "cupidasm",
                "cupiddis",
            ),
            "Bootstrap the tools that transfer ownership to every later cohort.",
        ),
        (
            "boot_and_kernel_assembly",
            ("boot_assembly", "kernel_assembly"),
            "Keep the four boot and kernel transforms plus the ISO lane fixture CupidASM-owned while retaining NASM only as an optional parity oracle.",
        ),
        (
            "kernel_and_drivers",
            tuple(
                sorted(
                    cohort
                    for cohort in sources_by_cohort
                    if cohort == "driver"
                    or (
                        cohort.startswith("kernel_")
                        and cohort not in {"kernel_assembly"}
                    )
                )
            ),
            "Move foundational strict C before vendored compatibility cohorts.",
        ),
        (
            "doom_and_vendored_c",
            ("doom_port", "vendored_doom"),
            "Preserve upstream behavior under a deliberate compatibility mode.",
        ),
        (
            "user_programs",
            ("user_program", "user_runtime_interface"),
            "Keep the checked-seed CupidC and CupidLD user build reproducible on Linux and Windows, keep the native Windows oracle explicit, then stage its validated executables deliberately.",
        ),
        (
            "embedded_cupid_sources",
            (
                "cupid_c_runtime_header",
                "cupid_c_program",
                "cupid_c_browser_fragment",
                "cupid_asm_demo",
            ),
            "Keep runtime CupidC/CupidASM regression corpora active through the host migration.",
        ),
    ]
    source_cohort_order = []
    for identifier, cohorts, rationale in cohort_definitions:
        paths = sorted(
            {
                path
                for cohort in cohorts
                for path in sources_by_cohort.get(cohort, [])
            }
        )
        if not paths:
            continue
        source_cohort_order.append(
            {
                "rank": len(source_cohort_order) + 1,
                "id": identifier,
                "cohorts": list(cohorts),
                "source_count": len(paths),
                "sample_sources": paths[:12],
                "rationale": rationale,
            }
        )
    return {
        "capability_priorities": capability_priorities,
        "source_cohort_order": source_cohort_order,
    }


def _abi_inventory(
    root: Path, transforms: list[dict[str, object]]
) -> dict[str, object] | None:
    makefile = root / "Makefile"
    if not makefile.is_file():
        return None
    make_text = makefile.read_text(encoding="utf-8", errors="replace")
    if "-m32" not in make_text or (
        "elf_i386" not in make_text and "elf32-i386" not in make_text
    ):
        return None

    linker_script = root / "link.ld"
    linker_record = None
    if linker_script.is_file():
        text = linker_script.read_text(encoding="utf-8", errors="replace")
        features = []
        for token in ("ALIGN", "ASSERT", "COMMON", "ENTRY", "SECTIONS"):
            if re.search(rf"\b{token}\b", text):
                features.append(token)
        if re.search(r"\*\s*\(", text):
            features.append("input_section_wildcards")
        if re.search(r"(?m)^\s*\.\s*=", text):
            features.append("location_counter")
        if re.search(r"(?m)^\s*[A-Za-z_]\w*\s*=", text):
            features.append("symbol_definitions")
        output_sections = sorted(
            set(
                re.findall(
                    r"(?m)^\s*(\.[A-Za-z_][\w.]*)\s*(?:ALIGN\([^)]*\)\s*)?:",
                    text,
                )
            )
        )
        linker_inputs = {
            str(source)
            for transform in transforms
            if transform["operation"] == "link_elf32_executable"
            for source in transform["inputs"]
        }
        linker_record = {
            "path": "link.ld",
            "sha256": _source_digest(linker_script),
            "features": sorted(features),
            "output_sections": output_sections,
            "declared_make_prerequisite": "link.ld" in linker_inputs,
        }

    return {
        "architecture": "i386",
        "endianness": "little",
        "data_model": "ILP32",
        "plain_char": "signed",
        "calling_convention": "cdecl",
        "stack_alignment_bytes": 16 if "-mstackrealign" in make_text else 4,
        "frame_pointer_preserved": "-fno-omit-frame-pointer" in make_text,
        "object_interchange": "ELF32 ET_REL",
        "final_kernel_container": "ELF32 ET_EXEC",
        "required_relocations": ["R_386_32", "R_386_PC32"],
        "linker_script": linker_record,
        "referenced_by_link_flags": "link.ld" in make_text,
    }


def _provenance(
    root: Path,
    models: list[BuildModel],
    sources: list[dict[str, object]],
) -> dict[str, object]:
    generator = Path(__file__).resolve()
    control_files = []
    for model in models:
        relative = (
            "Makefile"
            if model.directory == "."
            else f"{model.directory}/Makefile"
        )
        path = root / relative
        control_files.append(
            {
                "path": relative,
                "sha256": _source_digest(path),
            }
        )
    source_suffix_policy = root / SOURCE_SUFFIX_OWNERSHIP_POLICY
    if source_suffix_policy.is_file():
        control_files.append(
            {
                "path": SOURCE_SUFFIX_OWNERSHIP_POLICY,
                "sha256": _source_digest(source_suffix_policy),
            }
        )
    if any(
        "cupid_c_compiler" in transform.get("tools", [])
        for model in models
        for transform in model.transforms
    ):
        for relative in CUPIDC_KERNEL_CONTROL_FILES:
            path = root / relative
            if not path.is_file():
                raise AuditError(
                    f"CupidC ownership control file is missing: {relative}"
                )
            control_files.append(
                {
                    "path": relative,
                    "sha256": _source_digest(path),
                }
            )
    if any(
        any(
            marker in "\n".join(transform.get("recipe", []))
            for marker in (
                "$(CUPIDC_PRODUCTION_COMPILE)",
                "$(CUPIDLD_USER_LINK)",
            )
        )
        for model in models
        for transform in model.transforms
    ):
        for relative in CUPIDC_PRODUCTION_CONTROL_FILES:
            path = root / relative
            if not path.is_file():
                raise AuditError(
                    f"CupidC production ownership control file is missing: {relative}"
                )
            control_files.append(
                {
                    "path": relative,
                    "sha256": _source_digest(path),
                }
            )
    for module in (
        source_features, pe32, preprocessing, report, kernel_inputs, seed_runner,
        python_ast, publication, make_rules, profile_manifest, windows_behavior,
        fixed_point, behavior,
    ):
        source_path = Path(module.__file__)
        control_files.append({
            "path": f"tools/{source_path.name}",
            "sha256": _source_digest(source_path),
        })
    aggregate = hashlib.sha256()
    for source in sources:
        aggregate.update(
            (
                f"{source['path']}\0{source['origin']}\0"
                f"{source['sha256'] or 'generated'}\n"
            ).encode("utf-8")
        )
    return {
        "generator": {
            "path": "tools/build_graph_audit.py",
            "sha256": _source_digest(generator),
        },
        "control_files": control_files,
        "active_source_digest": aggregate.hexdigest(),
        "text_hash_policy": "canonical_lf",
    }


def _is_excluded_source_path(path: str) -> bool:
    return any(
        part.lower() in EXCLUDED_SOURCE_TREES for part in Path(path).parts
    )


def _wsl_worktree_git_prefix(root: Path) -> list[str] | None:
    if os.name != "posix":
        return None
    link = root / ".git"
    try:
        if not link.is_file():
            return None
        document = link.read_text(encoding="utf-8").strip()
    except (OSError, UnicodeError):
        return None
    windows_link = re.fullmatch(r"gitdir: ([A-Za-z]:[/\\].+)", document)
    if windows_link is None:
        return None
    try:
        translated = subprocess.run(
            ["wslpath", "-u", windows_link.group(1)],
            text=True,
            encoding="utf-8",
            errors="replace",
            capture_output=True,
        )
    except OSError:
        return None
    directory = translated.stdout.strip()
    if translated.returncode != 0 or not directory.startswith("/") or any(
        character in directory for character in ("\r", "\n", "\0")
    ):
        return None
    return ["git", "--git-dir", directory, "--work-tree", str(root)]


def _tracked_paths(root: Path) -> list[str] | None:
    prefix = ["git", "-C", str(root)]
    probe = subprocess.run(
        [*prefix, "rev-parse", "--show-toplevel"],
        text=True,
        encoding="utf-8",
        errors="replace",
        capture_output=True,
    )
    if probe.returncode != 0:
        translated_prefix = _wsl_worktree_git_prefix(root)
        if translated_prefix is None:
            return None
        prefix = translated_prefix
        probe = subprocess.run(
            [*prefix, "rev-parse", "--show-toplevel"],
            text=True,
            encoding="utf-8",
            errors="replace",
            capture_output=True,
        )
        if probe.returncode != 0:
            return None
    try:
        git_root = Path(probe.stdout.strip()).resolve()
    except OSError:
        return None
    if git_root != root.resolve():
        return None
    listing = subprocess.run(
        [*prefix, "ls-files", "-z"],
        capture_output=True,
    )
    if listing.returncode != 0:
        detail = listing.stderr.decode("utf-8", errors="replace").strip()
        raise AuditError(f"git could not enumerate tracked sources: {detail}")
    return [
        item.decode("utf-8", errors="surrogateescape").replace("\\", "/")
        for item in listing.stdout.split(b"\0")
        if item
    ]


def _staged_source_paths(root: Path) -> list[str]:
    paths = []
    for directory, children, files in os.walk(root):
        relative = Path(directory).relative_to(root)
        # A concurrent Windows build copies source.asm under the staging root.
        # Skip the private directory before opening any of its short-lived files.
        children[:] = [
            name for name in children if name.lower() not in EXCLUDED_SOURCE_TREES
        ]
        if not relative.parts:
            children[:] = [
                name for name in children
                if not re.fullmatch(r"\.cupidbuild-object-[0-9a-f]{8}", name)
            ]
        paths.extend((relative / name).as_posix() for name in files)
    return paths


def _source_universe(root: Path) -> list[str]:
    candidates = _tracked_paths(root)
    if candidates is None:
        candidates = _staged_source_paths(root)
    return sorted(
        path
        for path in candidates
        if not _is_excluded_source_path(path)
        and _language(path) is not None
        and (root / path).is_file()
    )


def _load_source_suffix_ownership_policy(root: Path) -> dict[str, object]:
    relative = SOURCE_SUFFIX_OWNERSHIP_POLICY
    path = root / relative
    if not path.is_file():
        if seed_runner.is_production_root(root):
            raise AuditError(
                f"source suffix ownership policy is missing: {relative}"
            )
        return {
            "path": None,
            "sha256": None,
            "residual_c_sources": {},
            "runtime_delivery_sources": [],
            "unreachable_cupid_c_sources": {},
        }

    def reject_duplicate_keys(
        pairs: list[tuple[str, object]],
    ) -> dict[str, object]:
        decoded: dict[str, object] = {}
        for key, value in pairs:
            if key in decoded:
                raise AuditError(
                    f"source suffix ownership policy repeats key: {key}"
                )
            decoded[key] = value
        return decoded

    try:
        decoded = json.loads(
            path.read_text(encoding="utf-8"),
            object_pairs_hook=reject_duplicate_keys,
        )
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise AuditError(
            f"source suffix ownership policy is invalid: {relative}: {error}"
        ) from error
    if not isinstance(decoded, dict):
        raise AuditError(
            "source suffix ownership policy root must be an object"
        )
    if set(decoded) != SOURCE_SUFFIX_POLICY_KEYS:
        missing = sorted(SOURCE_SUFFIX_POLICY_KEYS - set(decoded))
        unknown = sorted(set(decoded) - SOURCE_SUFFIX_POLICY_KEYS)
        raise AuditError(
            "source suffix ownership policy fields differ: "
            f"missing={missing!r}, unknown={unknown!r}"
        )
    if decoded["schema"] != SOURCE_SUFFIX_OWNERSHIP_SCHEMA:
        raise AuditError(
            "source suffix ownership policy schema differs: "
            f"expected={SOURCE_SUFFIX_OWNERSHIP_SCHEMA!r}, "
            f"actual={decoded['schema']!r}"
        )

    residual = decoded["residual_c_sources"]
    deliveries = decoded["runtime_delivery_sources"]
    unreachable_cupid_c = decoded["unreachable_cupid_c_sources"]
    if not isinstance(residual, dict) or not all(
        isinstance(key, str) and isinstance(value, str)
        for key, value in residual.items()
    ):
        raise AuditError(
            "source suffix ownership residual_c_sources must be a string map"
        )
    if not isinstance(deliveries, list) or not all(
        isinstance(value, str) for value in deliveries
    ):
        raise AuditError(
            "source suffix ownership runtime_delivery_sources must be a string list"
        )
    if not isinstance(unreachable_cupid_c, dict) or not all(
        isinstance(key, str) and isinstance(value, str)
        for key, value in unreachable_cupid_c.items()
    ):
        raise AuditError(
            "source suffix ownership unreachable_cupid_c_sources must be a string map"
        )

    def validate_path(value: str, suffix: str, subject: str) -> None:
        normalized = posixpath.normpath(value)
        if (
            not value
            or "\\" in value
            or posixpath.isabs(value)
            or re.match(r"^[A-Za-z]:", value) is not None
            or normalized != value
            or value.startswith("../")
            or Path(value).suffix.lower() != suffix
        ):
            raise AuditError(
                f"source suffix ownership {subject} path is invalid: {value!r}"
            )

    if list(residual) != sorted(residual):
        raise AuditError(
            "source suffix ownership residual_c_sources must be path-sorted"
        )
    if deliveries != sorted(deliveries) or len(deliveries) != len(
        set(deliveries)
    ):
        raise AuditError(
            "source suffix ownership runtime_delivery_sources must be a "
            "unique path-sorted list"
        )
    if list(unreachable_cupid_c) != sorted(unreachable_cupid_c):
        raise AuditError(
            "source suffix ownership unreachable_cupid_c_sources must be path-sorted"
        )
    for policy_path, role in residual.items():
        validate_path(policy_path, ".c", "residual C")
        if role != "active_host" and role not in SOURCE_SUFFIX_CLASSIFICATIONS:
            raise AuditError(
                "source suffix ownership residual C role is invalid: "
                f"{policy_path}: {role}"
            )
    for policy_path in deliveries:
        validate_path(policy_path, ".cc", "runtime delivery")
    for policy_path, classification in unreachable_cupid_c.items():
        validate_path(policy_path, ".cc", "unreachable Cupid C")
        if classification not in SOURCE_SUFFIX_CLASSIFICATIONS:
            raise AuditError(
                "source suffix ownership unreachable Cupid C classification "
                f"is invalid: {policy_path}: {classification}"
            )
    overlap = sorted(set(deliveries).intersection(unreachable_cupid_c))
    if overlap:
        raise AuditError(
            "source suffix ownership policy assigns active and unreachable "
            f"roles to the same path: {', '.join(overlap)}"
        )

    return {
        "path": relative,
        "sha256": _source_digest(path),
        "residual_c_sources": residual,
        "runtime_delivery_sources": deliveries,
        "unreachable_cupid_c_sources": unreachable_cupid_c,
    }


def _explicitly_excluded_sources(root: Path) -> set[str]:
    makefile = root / "Makefile"
    if not makefile.is_file():
        return set()
    text = makefile.read_text(encoding="utf-8", errors="replace")
    excluded: set[str] = set()
    for match in re.finditer(r"\$\(\s*filter-out\s+([^,\n]+),", text):
        for token in match.group(1).replace("\\", " ").split():
            normalized = token.replace("\\", "/")
            if "$" not in normalized and "%" not in normalized:
                if _language(normalized) is not None:
                    excluded.add(normalized)
    return excluded


def _unreachable_inventory(
    root: Path,
    active_sources: set[str],
) -> list[dict[str, object]]:
    universe = _source_universe(root)
    digests = {path: _source_digest(root / path) for path in universe}
    by_digest: dict[str, list[str]] = collections.defaultdict(list)
    for path, digest in digests.items():
        by_digest[digest].append(path)
    explicitly_excluded = _explicitly_excluded_sources(root)

    inventory = []
    for path in sorted(set(universe) - active_sources):
        duplicate_paths = sorted(
            candidate
            for candidate in by_digest[digests[path]]
            if candidate != path
        )
        relations = []
        known_relation = KNOWN_SOURCE_RELATIONS.get(path)
        known_policy = KNOWN_UNREACHABLE_SOURCE_POLICIES.get(path)
        if known_relation is not None and known_relation[1] in active_sources:
            relations.append(
                {
                    "kind": known_relation[0],
                    "path": known_relation[1],
                    "evidence": "audited project source relationship",
                }
            )
        relations.extend(
            {
                "kind": "exact_content_match",
                "path": candidate,
                "evidence": "canonical source SHA-256 equality",
            }
            for candidate in duplicate_paths
        )
        if path in explicitly_excluded:
            classification = "explicitly_excluded"
            reason = "listed in a Make filter-out expression"
        elif any(
            relation["kind"] == "historical_copy_of" for relation in relations
        ):
            classification = "historical_copy"
            reason = "diverged historical copy of an active implementation"
        elif any(
            relation["kind"] == "superseded_by" for relation in relations
        ):
            classification = "superseded"
            reason = "replaced by the recorded active implementation"
        elif known_policy is not None:
            classification, reason = known_policy
        elif duplicate_paths:
            classification = "exact_duplicate"
            reason = "content SHA-256 matches another source-like file"
        else:
            classification = "not_reached"
            reason = "not reachable from the supported Make target or include closure"
        inventory.append(
            {
                "path": path,
                "language": _language(path),
                "classification": classification,
                "reason": reason,
                "duplicate_of": duplicate_paths,
                "relations": relations,
                "lines": len(
                    (root / path)
                    .read_text(encoding="utf-8", errors="replace")
                    .splitlines()
                ),
                "sha256": digests[path],
            }
        )
    return inventory


def _c_source_ownership_contract(
    sources: list[dict[str, object]],
    unreachable_sources: list[dict[str, object]],
    policy: dict[str, object],
    runtime_owner_evidence: dict[str, str],
    strict_unreachable_cupid_c_ownership: bool,
    complete_supported_graph: bool,
) -> dict[str, object]:
    active_tracked_c = sorted(
        (
            source
            for source in sources
            if source["origin"] == "tracked" and source["language"] == "c"
        ),
        key=lambda source: str(source["path"]),
    )
    active_tracked_cupid_c = sorted(
        (
            source
            for source in sources
            if source["origin"] == "tracked"
            and source["language"] == "cupid_c"
        ),
        key=lambda source: str(source["path"]),
    )
    unreachable_tracked_c = sorted(
        (
            source
            for source in unreachable_sources
            if source["language"] == "c"
        ),
        key=lambda source: str(source["path"]),
    )
    unreachable_tracked_cupid_c = sorted(
        (
            source
            for source in unreachable_sources
            if source["language"] == "cupid_c"
        ),
        key=lambda source: str(source["path"]),
    )
    active_c_by_path = {
        str(source["path"]): source for source in active_tracked_c
    }
    active_cupid_c_by_path = {
        str(source["path"]): source for source in active_tracked_cupid_c
    }
    unreachable_c_by_path = {
        str(source["path"]): source for source in unreachable_tracked_c
    }
    unreachable_cupid_c_by_path = {
        str(source["path"]): source for source in unreachable_tracked_cupid_c
    }
    residual_policy = policy["residual_c_sources"]
    delivery_policy = policy["runtime_delivery_sources"]
    unreachable_cupid_c_policy = policy["unreachable_cupid_c_sources"]
    assert isinstance(residual_policy, dict)
    assert isinstance(delivery_policy, list)
    assert isinstance(unreachable_cupid_c_policy, dict)

    for path, role in residual_policy.items():
        active = active_c_by_path.get(path)
        unreachable = unreachable_c_by_path.get(path)
        if active is None and unreachable is None:
            raise AuditError(
                f"source suffix ownership policy path is missing: {path}"
            )
        if role == "active_host":
            if active is None or active["runtime_owner"] is not None:
                raise AuditError(
                    f"source suffix ownership policy expected active host C: {path}"
                )
            if "host_c_compiler" not in active["build_owners"]:
                raise AuditError(
                    "source suffix ownership active host C lacks a host "
                    f"compiler edge: {path}"
                )
        elif unreachable is None or unreachable["classification"] != role:
            actual = (
                "active"
                if active is not None
                else str(unreachable["classification"])
                if unreachable is not None
                else "missing"
            )
            raise AuditError(
                "source suffix ownership residual C classification differs: "
                f"{path}: expected={role}, actual={actual}"
            )

    for path in delivery_policy:
        source = active_cupid_c_by_path.get(path)
        if source is None:
            raise AuditError(
                f"source suffix ownership policy path is missing: {path}"
            )
        owners = set(source["build_owners"])
        if owners != {"cupid_builder", "cupid_object"}:
            raise AuditError(
                "source suffix runtime delivery policy lacks the exact "
                f"CupidBuild/CupidObj ownership edge: {path}"
            )

    for path, classification in unreachable_cupid_c_policy.items():
        source = unreachable_cupid_c_by_path.get(path)
        if source is None:
            raise AuditError(
                f"source suffix ownership policy path is missing: {path}"
            )
        if source["classification"] != classification:
            raise AuditError(
                "source suffix ownership unreachable Cupid C classification "
                f"differs: {path}: expected={classification}, "
                f"actual={source['classification']}"
            )

    if complete_supported_graph:
        unknown_residual_c = sorted(
            (set(active_c_by_path) | set(unreachable_c_by_path))
            - set(residual_policy)
        )
        if unknown_residual_c:
            raise AuditError(
                "tracked .c source lacks explicit residual ownership policy: "
                + ", ".join(unknown_residual_c)
            )
        unknown_unreachable_cupid_c = sorted(
            set(unreachable_cupid_c_by_path) - set(unreachable_cupid_c_policy)
        )
        if unknown_unreachable_cupid_c:
            raise AuditError(
                "unreachable tracked .cc source lacks explicit ownership "
                "policy: " + ", ".join(unknown_unreachable_cupid_c)
            )

    cupidc_owned = [
        str(source["path"])
        for source in active_tracked_c
        if source["runtime_owner"] == "CupidC"
    ]
    if cupidc_owned:
        noun = "source" if len(cupidc_owned) == 1 else "sources"
        raise AuditError(
            f"CupidC-owned tracked .c {noun} must use .cc: "
            + ", ".join(cupidc_owned)
        )
    unproven_active_cupid_c = [
        str(source["path"])
        for source in active_tracked_cupid_c
        if source["runtime_owner"] != "CupidC"
    ]
    if unproven_active_cupid_c:
        subject = (
            "source lacks"
            if len(unproven_active_cupid_c) == 1
            else "sources lack"
        )
        raise AuditError(
            f"tracked .cc {subject} independent CupidC ownership evidence: "
            + ", ".join(unproven_active_cupid_c)
        )
    for source in (
        unreachable_tracked_cupid_c
        if strict_unreachable_cupid_c_ownership
        else []
    ):
        path = str(source["path"])
        if path in unreachable_cupid_c_policy:
            continue
        has_explicit_relation = any(
            relation["kind"] in {"historical_copy_of", "superseded_by"}
            for relation in source["relations"]
        )
        if (
            source["classification"] == "explicitly_excluded"
            or has_explicit_relation
        ):
            continue
        raise AuditError(
            f"unreachable tracked .cc source lacks explicit ownership policy: {path}"
        )
    return {
        "status": "pass",
        "policy": {
            "path": policy["path"],
            "sha256": policy["sha256"],
            "residual_c_sources": len(residual_policy),
            "runtime_delivery_sources": len(delivery_policy),
            "unreachable_cupid_c_sources": len(unreachable_cupid_c_policy),
        },
        "tracked_c_sources": len(active_tracked_c)
        + len(unreachable_tracked_c),
        "active_tracked_c_sources": len(active_tracked_c),
        "cupidc_owned_tracked_c_sources": 0,
        "unreachable_tracked_c_sources": len(unreachable_tracked_c),
        "tracked_cupid_c_sources": (
            len(active_tracked_cupid_c) + len(unreachable_tracked_cupid_c)
        ),
        "active_tracked_cupid_c_sources": len(active_tracked_cupid_c),
        "proven_cupidc_owned_tracked_cupid_c_sources": len(
            active_tracked_cupid_c
        ),
        "unreachable_tracked_cupid_c_sources": len(
            unreachable_tracked_cupid_c
        ),
        "cupid_c_ownership_evidence": dict(
            sorted(
                collections.Counter(
                    runtime_owner_evidence[str(source["path"])]
                    for source in active_tracked_cupid_c
                ).items()
            )
        ),
        "active": [
            {
                "path": source["path"],
                "build_owners": source["build_owners"],
                "runtime_owner": source["runtime_owner"],
            }
            for source in active_tracked_c
        ],
        "unreachable": [
            {
                "path": source["path"],
                "classification": source["classification"],
            }
            for source in unreachable_tracked_c
        ],
        "unreachable_cupid_c": [
            {
                "path": source["path"],
                "classification": source["classification"],
                "policy": (
                    "source_suffix_policy"
                    if source["path"] in unreachable_cupid_c_policy
                    else "tracked_source_relation"
                    if source["relations"]
                    else "make_filter_out"
                ),
            }
            for source in unreachable_tracked_cupid_c
        ],
    }


def _active_assembly_ownership_contract(
    sources: list[dict[str, object]],
) -> dict[str, object]:
    active = sorted(
        (source for source in sources if source["language"] == "assembly"),
        key=lambda source: str(source["path"]),
    )
    active_by_path = {str(source["path"]): source for source in active}
    explicit_classifications = []
    for path, (classification, reason) in sorted(
        KNOWN_ACTIVE_ASSEMBLY_POLICIES.items()
    ):
        if classification not in ACTIVE_ASSEMBLY_POLICY_CLASSIFICATIONS:
            raise AuditError(
                "active assembly ownership classification is invalid: "
                f"{path}: {classification}"
            )
        source = active_by_path.get(path)
        if source is None:
            raise AuditError(
                f"active assembly ownership policy path is missing: {path}"
            )
        if source["build_owners"]:
            raise AuditError(
                "active assembly ownership policy path already has a build "
                f"owner: {path}"
            )
        explicit_classifications.append(
            {
                "path": path,
                "classification": classification,
                "reason": reason,
            }
        )
    ownerless = [source for source in active if not source["build_owners"]]
    uncategorized = [
        source
        for source in ownerless
        if str(source["path"]) not in KNOWN_ACTIVE_ASSEMBLY_POLICIES
    ]
    if uncategorized:
        paths = ", ".join(str(source["path"]) for source in uncategorized)
        subject = "source has" if len(uncategorized) == 1 else "sources have"
        raise AuditError(
            f"active assembly {subject} no build owner or explicit "
            f"classification: {paths}"
        )
    cupidasm_owned = [
        source for source in active if source["runtime_owner"] == "CupidASM"
    ]
    other_owned = [
        source
        for source in active
        if source["build_owners"] and source["runtime_owner"] != "CupidASM"
    ]
    startup_paths = set(TOOLCHAIN_CONTRACT_CUPIDASM_OWNERSHIP_INPUTS)
    return {
        "status": "pass",
        "active_sources": len(active),
        "cupidasm_owned_sources": len(cupidasm_owned),
        "other_owned_sources": len(other_owned),
        "ownerless_sources": len(ownerless),
        "explicit_classifications": explicit_classifications,
        "toolchain_startup_sources": sum(
            str(source["path"]) in startup_paths for source in active
        ),
    }


def _propagate_assembly_include_owners(
    source_build_owners: dict[str, set[str]],
    includes_by_source: dict[str, list[str]],
) -> None:
    """Give nested assembly includes the owners of their including source."""
    changed = True
    while changed:
        changed = False
        for source, includes in includes_by_source.items():
            if _language(source) != "assembly":
                continue
            owners = source_build_owners.get(source, set())
            if not owners:
                continue
            for included in includes:
                if _language(included) != "assembly":
                    continue
                before = len(source_build_owners[included])
                source_build_owners[included].update(owners)
                if len(source_build_owners[included]) != before:
                    changed = True


def _scan_build_features(
    transforms: list[dict[str, object]],
    collector: source_features.FeatureCollector,
) -> None:
    for transform in transforms:
        operation = str(transform["operation"])
        for source in transform["inputs"]:
            path = str(source)
            language = _language(path)
            feature_id = None
            if language == "c" and operation == "compile_c_to_elf32_object":
                feature_id = "c.output.elf32_relocatable"
            elif (
                language == "cupid_c"
                and operation == "compile_c_to_elf32_object"
            ):
                feature_id = "cupid_c.output.elf32_relocatable"
            elif (
                language == "assembly" and operation == "assemble_flat_binary"
            ):
                feature_id = "asm.output.flat_binary"
            elif (
                language == "assembly"
                and operation == "assemble_elf32_relocatable"
            ):
                feature_id = "asm.output.elf32_relocatable"
            elif language == "assembly" and operation in {
                "wrap_binary_as_elf32_relocatable",
                "wrap_text_as_elf32_relocatable",
            }:
                feature_id = "asm.delivery.embedded_source"
            elif language == "cupid_c" and operation in {
                "wrap_binary_as_elf32_relocatable",
                "wrap_text_as_elf32_relocatable",
            }:
                feature_id = "cupid_c.delivery.embedded_source"
            elif language == "c_header" and operation in {
                "wrap_binary_as_elf32_relocatable",
                "wrap_text_as_elf32_relocatable",
            }:
                feature_id = "cupid_c.delivery.embedded_header"
            if feature_id is not None:
                collector.add(
                    feature_id,
                    path,
                    1,
                    f"{operation} -> {transform['output']}",
                )


def build_audit(
    root: Path,
    make: str,
    target: str,
    supplemental_builds: list[tuple[str, str]] | None = None,
) -> dict[str, object]:
    root = root.resolve()
    production_root = seed_runner.is_production_root(root)
    if production_root:
        root_seed_inputs = _validate_cupidbuild_root_seed_make_binding(root, make)
        seed_runner.validate(root)
    source_suffix_policy = _load_source_suffix_ownership_policy(root)
    complete_supported_graph = production_root and {
        ("user", "all"),
        ("toolchain", "all"),
    }.issubset(set(supplemental_builds or []))
    strict_unreachable_cupid_c_ownership = (
        complete_supported_graph or not production_root
    )
    runtime_delivery_policy = set(
        source_suffix_policy["runtime_delivery_sources"]
    )
    root_model = _collect_build_model(root, make, target, ".")
    supplemental_models = [
        _collect_build_model(root, make, supplemental_target, directory)
        for directory, supplemental_target in (supplemental_builds or [])
    ]
    models = [root_model, *supplemental_models]
    if production_root:
        publishers = [step for step in root_model.transforms if step["output"] == "kernel-publisher"]
        if publishers != [{
            "output": "kernel-publisher",
            "inputs": [],
            "operation": "recursive_make",
            "tools": ["make"],
            "recipe": ["$(MAKE) -f bootstrap/host/Makefile publisher"],
        }] and any(step["recipe"][0].startswith("$(KERNEL_PUBLISHER)") for step in root_model.transforms):
            raise AuditError("Missing or changed kernel publisher build")
        _validate_cupidbuild_root_release_context(root_model.transforms, seed_inputs=root_seed_inputs)
        _validate_disk_image_delivery(root_model.transforms, seed_inputs=root_seed_inputs)
        _validate_kernel_flatten_delivery(
            root,
            make,
            root_model.transforms,
        )
        _validate_cupidbuild_kernel_compile_delivery(
            root_model.transforms,
            seed_inputs=_read_evaluated_make_variables(
                root, make, ("PRODUCTION_SEED_INPUTS",)
            )["PRODUCTION_SEED_INPUTS"].split(),
        )
        doom_values = _read_evaluated_make_variables(
            root, make, ("PRODUCTION_SEED_INPUTS", "DOOM_CUPIDC_HEADERS")
        )
        _validate_cupidbuild_doom_compile_delivery(
            root_model.transforms,
            seed_inputs=doom_values["PRODUCTION_SEED_INPUTS"].split(),
            headers=doom_values["DOOM_CUPIDC_HEADERS"].split(),
        )
        _validate_cupidbuild_generated_compile_delivery(
            root_model.transforms,
            seed_inputs=_read_evaluated_make_variables(
                root, make, ("PRODUCTION_SEED_INPUTS",)
            )["PRODUCTION_SEED_INPUTS"].split(),
        )
        for model in supplemental_models:
            if model.directory == "user":
                user_seed_inputs = _validate_cupidbuild_user_make_binding(root, make)
                _validate_cupidbuild_user_compile_delivery(
                    model.transforms, seed_inputs=user_seed_inputs,
                )
                _validate_cupidbuild_user_link_delivery(
                    model.transforms, seed_inputs=user_seed_inputs,
                )
                _validate_cupidbuild_user_abi_delivery(
                    model.transforms, seed_inputs=user_seed_inputs,
                )
        _validate_iso_pattern_delivery(
            root_model.transforms,
            seed_inputs=_read_evaluated_make_variables(
                root, make, ("PRODUCTION_SEED_INPUTS",)
            )["PRODUCTION_SEED_INPUTS"].split(),
        )
        iso_pair_inputs, iso_fixture_inputs = _validate_iso_image_make_binding(root, make)
        _validate_iso_image_delivery(root_model.transforms, pair_inputs=iso_pair_inputs,
                                     fixture_inputs=iso_fixture_inputs)
    profile_manifest.validate_delivery(
        root,
        root_model.transforms,
    )
    _validate_cupidc_kernel_compile_make_binding(
        root,
        make,
        root_model.transforms,
    )
    _validate_cupidc_production_make_bindings(root, make, models)
    if production_root and any(
        model.directory == "toolchain" and model.root_target == "all" for model in models
    ):
        _validate_sdk_verifier_make_binding(root / "toolchain", make)

    direct_sources = set().union(*(model.direct_sources for model in models))
    generated_sources = set().union(
        *(model.generated_sources for model in models)
    )
    forced_sources = set().union(*(model.forced_sources for model in models))
    includes_by_source: dict[str, list[str]] = {}
    build_memberships: dict[str, set[str]] = collections.defaultdict(set)
    for model in models:
        model_sources = set(model.direct_sources | model.forced_sources)
        model_sources.update(model.includes_by_source)
        for included in model.includes_by_source.values():
            model_sources.update(included)
        for source, includes in model.includes_by_source.items():
            includes_by_source[source] = sorted(
                set(includes_by_source.get(source, [])) | set(includes)
            )
        for source in model_sources:
            build_memberships[source].add(model.directory)

    all_sources = set(direct_sources | forced_sources)
    all_sources.update(includes_by_source)
    for included in includes_by_source.values():
        all_sources.update(included)

    all_transforms = [
        transform for model in models for transform in model.transforms
    ]
    source_build_owners: dict[str, set[str]] = collections.defaultdict(set)
    for transform in all_transforms:
        if transform.get("operation") == "verify_toolchain_manifest":
            continue
        ownership_inputs = transform["inputs"]
        if transform.get("operation") == "generate_toolchain_manifest":
            build_inputs = set(TOOLCHAIN_MANIFEST_CONTRACT_BUILD_INPUTS) | set(HOST_BOOTSTRAP_INPUTS)
            ownership_inputs = [
                source for source in ownership_inputs if source in build_inputs
            ]
        for source in ownership_inputs:
            if source in all_sources:
                source_build_owners[source].update(transform["tools"])
    for source in _toolchain_contract_cupidc_ownership_inputs(models):
        if source in all_sources:
            source_build_owners[source].add("cupid_c_contract")
    for source in _toolchain_contract_cupidasm_ownership_inputs(models):
        if source in all_sources:
            source_build_owners[source].add("cupid_assembler")
    _propagate_assembly_include_owners(
        source_build_owners,
        includes_by_source,
    )

    scan_inputs = []
    for relative in sorted(all_sources):
        language = _language(relative)
        if language is not None and relative not in generated_sources:
            scan_inputs.append((relative, root / relative, language))
    feature_collector = source_features.scan_sources(scan_inputs)
    _scan_build_features(all_transforms, feature_collector)

    sources = []
    runtime_owner_evidence_by_path: dict[str, str] = {}
    for relative in sorted(all_sources):
        path = root / relative
        generated = relative in generated_sources
        language = _language(relative)
        owners = sorted(source_build_owners.get(relative, set()))
        runtime_owner = None
        runtime_owner_evidence = None
        if language == "cupid_c" and "cupid_c_compiler" in owners:
            runtime_owner = "CupidC"
            runtime_owner_evidence = "checked_cupidc_compile"
        elif language == "cupid_c" and "cupid_c_contract" in owners:
            runtime_owner = "CupidC"
            runtime_owner_evidence = "checked_cupidc_contract"
        elif language == "cupid_c" and relative in runtime_delivery_policy:
            runtime_owner = "CupidC"
            runtime_owner_evidence = "explicit_runtime_delivery_policy"
        elif language in {"c", "c_header"} and "cupid_c_compiler" in owners:
            runtime_owner = "CupidC"
            runtime_owner_evidence = "checked_cupidc_compile"
        elif language == "assembly" and (
            "cupid_assembler" in owners
            or (
                {"host_object_copy", "cupid_object"}.intersection(owners)
                and "nasm" not in owners
            )
        ):
            runtime_owner = "CupidASM"
            runtime_owner_evidence = "active_cupidasm_edge"
        elif language == "c_header" and {
            "host_object_copy",
            "cupid_object",
        }.intersection(owners):
            runtime_owner = "CupidC"
            runtime_owner_evidence = "cupidobj_runtime_delivery"
        if runtime_owner_evidence is not None:
            runtime_owner_evidence_by_path[relative] = runtime_owner_evidence
        sources.append(
            {
                "path": relative,
                "language": language,
                "origin": "generated" if generated else "tracked",
                "cohort": _source_cohort(relative, language, generated),
                "reachability": (
                    "direct_build_input"
                    if relative in direct_sources
                    else "forced_include"
                    if relative in forced_sources
                    else "transitive_include"
                ),
                "builds": sorted(build_memberships.get(relative, set())),
                "build_owners": owners,
                "runtime_owner": runtime_owner,
                "includes": includes_by_source.get(relative, []),
                "features": feature_collector.for_source(relative),
                "lines": (
                    None
                    if generated
                    else len(
                        path.read_text(
                            encoding="utf-8", errors="replace"
                        ).splitlines()
                    )
                ),
                "sha256": None if generated else _source_digest(path),
            }
        )

    unreachable_sources = _unreachable_inventory(root, all_sources)
    contracts: dict[str, object] = {}
    contracts["c_source_ownership"] = _c_source_ownership_contract(
        sources,
        unreachable_sources,
        source_suffix_policy,
        runtime_owner_evidence_by_path,
        strict_unreachable_cupid_c_ownership,
        complete_supported_graph,
    )
    contracts["assembly_source_ownership"] = (
        _active_assembly_ownership_contract(sources)
    )
    artifact_contract = _artifact_coverage_contract(
        root,
        make,
        root_model.rules,
        root_model.transforms,
    )
    if artifact_contract is not None:
        contracts["bootstrap_artifact_coverage"] = artifact_contract
    contracts["c_preprocessor_include_operands"] = (
        preprocessing.include_operands_contract(
            root,
            all_sources,
            generated_sources,
        )
    )
    # Share only the parsed rows during this audit. Key by text so a live
    # edit cannot reuse the old directives, even with the same timestamp.
    directives = functools.cache(preprocessing.directive_lines)
    contracts["c_preprocessor_line_directives"] = (
        preprocessing.line_directives_contract(
            root,
            all_sources,
            generated_sources,
            directives=directives,
        )
    )
    contracts["c_preprocessor_conditionals"] = (
        preprocessing.conditionals_contract(
            root,
            all_sources,
            generated_sources,
            directives=directives,
        )
    )
    contracts["c_preprocessor_pragmas"] = preprocessing.pragmas_contract(
        root,
        all_sources,
        generated_sources,
        directives=directives,
    )
    contracts["c_preprocessor_cupid_exe"] = preprocessing.cupid_exe_contract(
        root,
        all_sources,
        generated_sources,
        directives=directives,
    )
    directives.cache_clear()
    feature_inventory = feature_collector.inventory()
    roadmap = _roadmap(sources, feature_inventory)
    abi = _abi_inventory(root, all_transforms)
    provenance = _provenance(root, models, sources)

    audit = {
        "schema": SCHEMA,
        "abi": abi,
        "provenance": provenance,
        "build": {
            "directory": root_model.directory,
            "root_target": target,
            "include_search_paths": root_model.include_search_paths,
            "forced_includes": sorted(root_model.forced_sources),
            "transforms": root_model.transforms,
        },
        "supplemental_builds": [
            {
                "directory": model.directory,
                "root_target": model.root_target,
                "include_search_paths": model.include_search_paths,
                "forced_includes": sorted(model.forced_sources),
                "transforms": model.transforms,
            }
            for model in supplemental_models
        ],
        "contracts": contracts,
        "features": feature_inventory,
        "roadmap": roadmap,
        "sources": sources,
        "unreachable_sources": unreachable_sources,
        "summary": {
            "active_sources": len(sources),
            "unreachable_sources": len(unreachable_sources),
            "features": len(feature_inventory),
            "transforms": len(all_transforms),
        },
    }
    if {model.directory for model in models} == {".", "user", "toolchain"}:
        _validate_c_preprocessor_make_profiles(root, make)
        _validate_hosted_i386_contract_profiles(root)
        contracts["cupid_toolchain_fixed_point"] = (
            _cupid_toolchain_fixed_point_contract(root)
        )
        active_manifest = _c_preprocessor_active_cases_manifest(audit)
        contracts["c_preprocessor_translation_units"] = (
            _c_preprocessor_translation_unit_contract(active_manifest)
        )
    return audit


def _c_preprocessor_logical_path(path: str) -> str:
    normalized = path.replace("\\", "/")
    if (
        not normalized
        or normalized.startswith("/")
        or re.match(r"^[A-Za-z]:/", normalized)
        or posixpath.normpath(normalized) != normalized
        or normalized == ".."
        or normalized.startswith("../")
    ):
        raise AuditError(
            f"CupidC active preprocessing case is not repository-relative: {path!r}"
        )
    return f"/{normalized}"


def _c_preprocessor_compile_recipe_tokens(
    transform: dict[str, object],
) -> list[str]:
    output = str(transform.get("output", "<unknown>"))
    recipe = transform.get("recipe")
    if (
        not isinstance(recipe, list)
        or len(recipe) != 1
        or not isinstance(recipe[0], str)
        or "\n" in recipe[0]
        or "\r" in recipe[0]
    ):
        raise AuditError(
            f"CupidC active preprocessing compile recipe is not exactly one "
            f"command for {output}"
        )
    try:
        tokens = shlex.split(recipe[0], comments=False, posix=True)
        uncommented_tokens = shlex.split(recipe[0], comments=True, posix=True)
    except ValueError as exc:
        raise AuditError(
            f"could not tokenize CupidC compile recipe for {output}: {exc}"
        ) from exc
    if tokens != uncommented_tokens:
        raise AuditError(
            f"CupidC active preprocessing compile recipe contains a shell "
            f"comment for {output}"
        )
    if not tokens:
        raise AuditError(
            f"CupidC active preprocessing compile recipe is empty for {output}"
        )
    return tokens


def _c_preprocessor_require_compiler_invocation(
    transform: dict[str, object],
    tokens: list[str],
    expected_argument_profile: list[str],
    subject: str,
) -> None:
    output = str(transform.get("output", "<unknown>"))
    if tokens[0] not in {"$(CC)", "${CC}"}:
        raise AuditError(
            f"CupidC active preprocessing compile recipe does not invoke "
            f"$(CC) directly for {output}: {tokens[0]!r}"
        )
    recipe = transform.get("recipe")
    if not isinstance(recipe, list) or not isinstance(recipe[0], str):
        raise AuditError(
            f"CupidC active preprocessing compile recipe is absent for {output}"
        )
    argument_profile: list[str] = []
    for token in tokens[1:]:
        if token == "$<":
            continue
        if "`" in token:
            raise AuditError(
                f"CupidC active preprocessing compile recipe has unmodeled "
                f"shell substitution for {output}: {token!r}"
            )
        if any(character in token for character in ";&|<>"):
            raise AuditError(
                f"CupidC active preprocessing compile recipe has unmodeled "
                f"shell control for {output}: {token!r}"
            )
    for index, token in enumerate(tokens):
        marker_match = re.fullmatch(
            r"\$\(([A-Za-z_][A-Za-z0-9_]*)\)|"
            r"\$\{([A-Za-z_][A-Za-z0-9_]*)\}",
            token,
        )
        if marker_match is not None:
            marker = marker_match.group(1) or marker_match.group(2)
            if (
                re.search(rf"(?<!\S){re.escape(token)}(?!\S)", recipe[0])
                is None
            ):
                raise AuditError(
                    f"CupidC active preprocessing compiler argument profile "
                    f"differs for {subject}: Make marker {marker!r} is not an "
                    f"unquoted argument"
                )
            argument_profile.append(marker)
        elif token == "-I../kernel/lang":
            argument_profile.append(token)
        elif token == "-x":
            argument_profile.append(token)
        elif index > 0 and tokens[index - 1] == "-x":
            argument_profile.append(token)
    if argument_profile != expected_argument_profile:
        raise AuditError(
            f"CupidC active preprocessing compiler argument profile differs "
            f"for {subject}: expected={expected_argument_profile!r}, "
            f"actual={argument_profile!r}"
        )


def _c_preprocessor_recipe_markers(
    transform: dict[str, object], allowed: set[str]
) -> collections.Counter[str]:
    output = str(transform.get("output", "<unknown>"))
    recipe = transform.get("recipe")
    if not isinstance(recipe, list) or not all(
        isinstance(line, str) for line in recipe
    ):
        raise AuditError(
            f"CupidC active preprocessing recipe is absent for {output}"
        )
    recipe_text = "\n".join(recipe)
    markers: collections.Counter[str] = collections.Counter()
    automatic_variables = frozenset("@%<?^+|*")
    index = 0
    while index < len(recipe_text):
        if recipe_text[index] != "$":
            index += 1
            continue
        if index + 1 >= len(recipe_text):
            raise AuditError(
                f"CupidC active preprocessing found an unmodeled recipe "
                f"dollar reference for {output}: trailing '$'"
            )
        opener = recipe_text[index + 1]
        if opener in "({":
            closer = ")" if opener == "(" else "}"
            end = recipe_text.find(closer, index + 2)
            if end < 0:
                raise AuditError(
                    f"CupidC active preprocessing found an unmodeled recipe "
                    f"Make reference/function for {output}: "
                    f"{recipe_text[index:]!r}"
                )
            reference = recipe_text[index : end + 1]
            name = recipe_text[index + 2 : end]
            if re.fullmatch(r"[A-Za-z_][A-Za-z0-9_]*", name) is None:
                raise AuditError(
                    f"CupidC active preprocessing found an unmodeled recipe "
                    f"Make reference/function for {output}: {reference!r}"
                )
            markers[name] += 1
            index = end + 1
            continue
        if opener in automatic_variables:
            index += 2
            continue
        raise AuditError(
            f"CupidC active preprocessing found an unmodeled recipe dollar "
            f"reference for {output}: {recipe_text[index : index + 2]!r}"
        )
    unknown = sorted(set(markers) - allowed)
    if unknown:
        raise AuditError(
            f"CupidC active preprocessing found unknown recipe marker(s) for "
            f"{output}: {', '.join(unknown)}"
        )
    return markers


def _c_preprocessor_literal_recipe_flags(
    transform: dict[str, object], tokens: list[str] | None = None
) -> list[str]:
    if tokens is None:
        recipe = transform.get("recipe")
        if not isinstance(recipe, list):
            return []
        tokens = []
        for line in recipe:
            if not isinstance(line, str):
                continue
            try:
                tokens.extend(shlex.split(line, posix=True))
            except ValueError as exc:
                raise AuditError(
                    f"could not tokenize CupidC compile recipe for "
                    f"{transform.get('output')}: {exc}"
                ) from exc
    safe_recipe_flags = {"-c", "-o", "-Os"}
    return sorted(
        token
        for token in tokens
        if (token.startswith("-") and token not in safe_recipe_flags)
        or token.startswith("@")
        or re.match(r"^[A-Za-z_][A-Za-z0-9_]*=", token) is not None
    )


def _c_preprocessor_one_c_root(transform: dict[str, object]) -> str:
    output = str(transform.get("output", "<unknown>"))
    inputs = transform.get("inputs")
    if not isinstance(inputs, list) or not all(
        isinstance(path, str) for path in inputs
    ):
        raise AuditError(
            f"CupidC active preprocessing inputs are absent for {output}"
        )
    roots = [path for path in inputs if _language(path) in {"c", "cupid_c"}]
    if len(roots) != 1:
        rendered = ", ".join(roots) if roots else "<none>"
        raise AuditError(
            f"CupidC active preprocessing expected exactly one "
            f"C translation-unit root for {output}; "
            f"found {len(roots)}: {rendered}"
        )
    return roots[0]


def _c_preprocessor_profile_for_c_transform(
    directory: str, transform: dict[str, object]
) -> str:
    output = str(transform.get("output", "<unknown>"))
    if transform.get("tools") == ["cupid_builder", "cupid_c_compiler"]:
        root = _c_preprocessor_one_c_root(transform)
        if root in _CUPIDBUILD_USER_SOURCES:
            if (directory != "user"
                    or output != "user/build/" + Path(root).with_suffix(".o").name
                    or transform.get("recipe") != _cupidbuild_user_compile_recipe()
                    or transform.get("operation") != "compile_c_to_elf32_object"):
                raise AuditError(f"CupidBuild user compile recipe differs for {output}")
            return "USER_I386"
        if root in _CUPIDBUILD_GENERATED_SOURCES:
            if (directory != "."
                    or output != Path(root).with_suffix(".o").as_posix()
                    or transform.get("recipe") != _cupidbuild_generated_compile_recipe(root)
                    or transform.get("operation") != "compile_c_to_elf32_object"):
                raise AuditError(f"CupidBuild generated compile recipe differs for {output}")
            return "KERNEL_I386"
        if root in (*_CUPIDBUILD_DOOM_COMPAT_SOURCES, *_CUPIDBUILD_DOOM_TREE_SOURCES):
            if (directory != "."
                    or output != Path(root).with_suffix(".o").as_posix()
                    or transform.get("recipe") != _cupidbuild_doom_compile_recipe(root)
                    or transform.get("operation") != "compile_c_to_elf32_object"):
                raise AuditError(f"CupidBuild Doom compile recipe differs for {output}")
            return ("DOOM_COMPAT_I386" if root in _CUPIDBUILD_DOOM_COMPAT_SOURCES
                    else "DOOM_TREE_I386")
        if (
            directory != "."
            or root not in kernel_inputs.KERNEL_INPUT_CLOSURES
            or output != str(Path(root).with_suffix(".o")).replace("\\", "/")
            or transform.get("recipe") != _cupidbuild_kernel_compile_recipe(root)
            or transform.get("operation") != "compile_c_to_elf32_object"
        ):
            raise AuditError(
                f"CupidBuild kernel compile recipe differs for {output}"
            )
        return "KERNEL_I386"
    recipe_tokens = _c_preprocessor_compile_recipe_tokens(transform)
    if transform.get("tools") == ["cupid_c_compiler", "host_python"]:
        markers = _c_preprocessor_recipe_markers(
            transform,
            {"CUPIDC_KERNEL_COMPILE", "CUPIDC_PRODUCTION_COMPILE"},
        )
        root = _c_preprocessor_one_c_root(transform)
        if "CUPIDC_PRODUCTION_COMPILE" in markers:
            expected_markers = collections.Counter(
                {"CUPIDC_PRODUCTION_COMPILE": 1}
            )
            if directory == ".":
                if root not in {
                    "kernel/util/bin_programs_gen.cc",
                    "kernel/util/demos_programs_gen.cc",
                    "kernel/util/docs_programs_gen.cc",
                }:
                    raise AuditError(
                        "CupidC generated-install wrapper found an "
                        f"unapproved root: {root}"
                    )
                source_argument = "$<"
                output_argument = "$@"
                profile = "KERNEL_I386"
            elif directory == "user":
                if root not in {
                    "user/examples/cat.cc",
                    "user/examples/hello.cc",
                    "user/examples/ls.cc",
                }:
                    raise AuditError(
                        f"CupidC user wrapper found an unapproved root: {root}"
                    )
                source_argument = "user/$<"
                output_argument = "user/$@"
                profile = "USER_I386"
            else:
                raise AuditError(
                    "CupidC production wrapper is outside an approved "
                    f"build root for {output}: {directory!r}"
                )
            expected_tokens = [
                "$(CUPIDC_PRODUCTION_COMPILE)",
                "--source",
                source_argument,
                "--output",
                output_argument,
            ]
        else:
            expected_markers = collections.Counter(
                {"CUPIDC_KERNEL_COMPILE": 1}
            )
            if directory != ".":
                raise AuditError(
                    "CupidC kernel compile wrapper is outside the root "
                    f"build for {output}: {directory!r}"
                )
            doom_compat_roots = {
                "kernel/doom/dglibc.cc",
                "kernel/doom/doom_libc_stubs.cc",
                "kernel/doom/doomgeneric_cupidos.cc",
            }
            if root in doom_compat_roots:
                expected_tokens = [
                    "$(CUPIDC_KERNEL_COMPILE)",
                    "--profile",
                    "doom-compat",
                    "--source",
                    root,
                    "--output",
                    output,
                ]
                profile = "DOOM_COMPAT_I386"
            elif root == "kernel/doom/i_sound_cupidos.cc":
                expected_tokens = [
                    "$(CUPIDC_KERNEL_COMPILE)",
                    "--profile",
                    "doom-tree",
                    "--source",
                    root,
                    "--output",
                    output,
                ]
                profile = "DOOM_TREE_I386"
            elif root.startswith("kernel/doom/src/"):
                expected_tokens = [
                    "$(CUPIDC_KERNEL_COMPILE)",
                    "--profile",
                    "doom-tree",
                    "--source",
                    "$<",
                    "--output",
                    "$@",
                ]
                profile = "DOOM_TREE_I386"
            else:
                expected_tokens = [
                    "$(CUPIDC_KERNEL_COMPILE)",
                    "--source",
                    root,
                    "--output",
                    output,
                ]
                profile = "KERNEL_I386"
        if markers != expected_markers:
            raise AuditError(
                "CupidC compile wrapper markers differ for "
                f"{output}: expected={dict(expected_markers)!r}, "
                f"actual={dict(sorted(markers.items()))!r}"
            )
        if recipe_tokens != expected_tokens:
            raise AuditError(
                "CupidC compile wrapper arguments differ for "
                f"{output}: expected={expected_tokens!r}, "
                f"actual={recipe_tokens!r}"
            )
        return profile
    if directory == ".":
        markers = _c_preprocessor_recipe_markers(
            transform,
            {
                "CC",
                "CFLAGS",
                "CFLAGS_DOOM",
                "CFLAGS_DOOM_TREE",
                "OPT",
            },
        )
        profiles = {
            "CFLAGS": "KERNEL_I386",
            "CFLAGS_DOOM": "DOOM_COMPAT_I386",
            "CFLAGS_DOOM_TREE": "DOOM_TREE_I386",
        }
    elif directory == "user":
        markers = _c_preprocessor_recipe_markers(transform, {"CC", "CFLAGS"})
        profiles = {"CFLAGS": "USER_I386"}
    elif directory == "toolchain":
        markers = _c_preprocessor_recipe_markers(
            transform, {"CC", "CPPFLAGS", "CFLAGS"}
        )
        expected_markers = collections.Counter(
            {"CC": 1, "CPPFLAGS": 1, "CFLAGS": 1}
        )
        if markers != expected_markers:
            raise AuditError(
                f"CupidC active preprocessing hosted recipe markers differ "
                f"for {output}: "
                f"expected={dict(sorted(expected_markers.items()))!r}, "
                f"actual={dict(sorted(markers.items()))!r}"
            )
        profiles = {"CFLAGS": "HOSTED_TOOLCHAIN_64"}
    else:
        raise AuditError(
            f"CupidC active preprocessing has no profile for supported build "
            f"directory {directory!r} ({output})"
        )
    selected_markers = [marker for marker in profiles if marker in markers]
    selected = [profiles[marker] for marker in selected_markers]
    if len(selected) != 1:
        rendered = ", ".join(sorted(markers)) if markers else "<none>"
        raise AuditError(
            f"CupidC active preprocessing expected exactly one profile recipe "
            f"marker for {output}; found {len(selected)} in: {rendered}"
        )
    selected_marker = selected_markers[0]
    if directory != "toolchain":
        expected_markers = collections.Counter({"CC": 1, selected_marker: 1})
        if directory == "." and "OPT" in markers:
            expected_markers["OPT"] = 1
        if markers != expected_markers:
            raise AuditError(
                f"CupidC active preprocessing recipe markers differ for "
                f"{output}: "
                f"expected={dict(sorted(expected_markers.items()))!r}, "
                f"actual={dict(sorted(markers.items()))!r}"
            )
    literal_flags = _c_preprocessor_literal_recipe_flags(
        transform, recipe_tokens
    )
    if directory == "toolchain":
        unexpected_literal_flags = [
            flag
            for flag in literal_flags
            if flag not in {"-I../kernel/lang", "-x"}
        ]
        if unexpected_literal_flags:
            raise AuditError(
                f"CupidC active preprocessing found literal preprocessor "
                f"flag(s) outside the selected profile for {output}: "
                f"{unexpected_literal_flags!r}"
            )
        logical = _c_preprocessor_logical_path(
            _c_preprocessor_one_c_root(transform)
        )
        bridge_source = logical in _C_PP_HOSTED_BRIDGE_CASES
        expected_literal_flags = (
            ["-I../kernel/lang", "-x"]
            if bridge_source and logical.endswith(".cc")
            else ["-I../kernel/lang"]
            if bridge_source
            else ["-x"]
            if logical.endswith(".cc")
            else []
        )
        if literal_flags != expected_literal_flags:
            raise AuditError(
                f"CupidC active preprocessing hosted bridge recipe differs "
                f"for {logical}: expected_bridge={bridge_source!r}, "
                f"actual_flags={literal_flags!r}"
            )
        expected_argument_profile = ["CC", "CPPFLAGS"]
        if bridge_source:
            expected_argument_profile.append("-I../kernel/lang")
        expected_argument_profile.append("CFLAGS")
        if logical.endswith(".cc"):
            expected_argument_profile.extend(("-x", "c"))
        _c_preprocessor_require_compiler_invocation(
            transform, recipe_tokens, expected_argument_profile, logical
        )
        return "HOSTED_KERNEL_BRIDGE_64" if bridge_source else selected[0]
    if literal_flags:
        raise AuditError(
            f"CupidC active preprocessing found literal preprocessor "
            f"flag(s) outside the selected profile for {output}: "
            f"{literal_flags!r}"
        )
    expected_argument_profile = ["CC", selected_marker]
    if directory == "." and "OPT" in markers:
        expected_argument_profile.append("OPT")
    _c_preprocessor_require_compiler_invocation(
        transform, recipe_tokens, expected_argument_profile, output
    )
    return selected[0]


def _c_preprocessor_profile_configuration() -> tuple[
    tuple[tuple[str, str, str], ...],
    tuple[tuple[str, str, str], ...],
    tuple[tuple[str, str], ...],
]:
    include_roots: list[tuple[str, str, str]] = []
    for profile in ("KERNEL_I386", "DOOM_COMPAT_I386", "DOOM_TREE_I386"):
        include_roots.extend(
            (profile, root, _C_PP_INCLUDE_BOTH)
            for root in _C_PP_KERNEL_INCLUDE_ROOTS
        )
        if profile != "KERNEL_I386":
            include_roots.extend(
                (profile, root, _C_PP_INCLUDE_BOTH)
                for root in _C_PP_DOOM_EXTRA_INCLUDE_ROOTS
            )
    include_roots.append(("USER_I386", "/user", _C_PP_INCLUDE_BOTH))
    include_roots.extend(
        (
            ("HOSTED_TOOLCHAIN_64", "/toolchain", _C_PP_INCLUDE_BOTH),
            (
                "HOSTED_KERNEL_BRIDGE_64",
                "/toolchain",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_KERNEL_BRIDGE_64",
                "/kernel/lang",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_LINUX",
                "/toolchain",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_LINUX",
                "/toolchain/hosted/i386-linux/include",
                "CTOOL_C_PP_INCLUDE_ANGLE",
            ),
            (
                "HOSTED_I386_WINDOWS",
                "/toolchain",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_WINDOWS",
                "/toolchain/hosted/i386-linux/include",
                "CTOOL_C_PP_INCLUDE_ANGLE",
            ),
            (
                "HOSTED_I386_KERNEL_BRIDGE",
                "/toolchain",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_KERNEL_BRIDGE",
                "/kernel/lang",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_KERNEL_BRIDGE",
                "/toolchain/hosted/i386-linux/include",
                "CTOOL_C_PP_INCLUDE_ANGLE",
            ),
            (
                "HOSTED_I386_LINUX_GNU",
                "/toolchain",
                _C_PP_INCLUDE_BOTH,
            ),
            (
                "HOSTED_I386_LINUX_GNU",
                "/toolchain/hosted/i386-linux/include",
                "CTOOL_C_PP_INCLUDE_ANGLE",
            ),
        )
    )

    for profile in _C_PP_WINDOWS_UTF8_CASES:
        include_roots.extend(
            (
                (profile, "/toolchain", _C_PP_INCLUDE_BOTH),
                (
                    profile,
                    "/toolchain/hosted/i386-linux/include",
                    "CTOOL_C_PP_INCLUDE_ANGLE",
                ),
            )
        )

    macros: list[tuple[str, str, str]] = []
    for profile in (
        "KERNEL_I386",
        "DOOM_COMPAT_I386",
        "DOOM_TREE_I386",
        "USER_I386",
    ):
        macros.extend(
            (profile, name, replacement)
            for name, replacement in _C_PP_COMMON_I386_MACROS
        )
        if profile in {
            "KERNEL_I386",
            "DOOM_COMPAT_I386",
            "DOOM_TREE_I386",
        }:
            macros.append((profile, "__SSE2__", "1"))
        if profile == "KERNEL_I386":
            macros.append((profile, "DEBUG", "1"))
        elif profile == "DOOM_TREE_I386":
            macros.extend(
                (
                    (profile, "DEFAULT_SAVEGAMEDIR", '"/home/doom/"'),
                    (profile, "DOOM_PORT_CUPIDOS", "1"),
                )
            )
    macros.extend(
        (
            ("FREESTANDING_I386", "__SIZEOF_POINTER__", "4"),
            ("HOSTED_TOOLCHAIN_64", "__SIZEOF_POINTER__", "8"),
            ("HOSTED_KERNEL_BRIDGE_64", "__SIZEOF_POINTER__", "8"),
            ("HOSTED_I386_LINUX", "__SIZEOF_POINTER__", "4"),
            ("HOSTED_I386_WINDOWS", "__SIZEOF_POINTER__", "4"),
            ("HOSTED_I386_WINDOWS", "_WIN32", "1"),
            ("HOSTED_I386_KERNEL_BRIDGE", "__SIZEOF_POINTER__", "4"),
            ("HOSTED_I386_LINUX_GNU", "__SIZEOF_POINTER__", "4"),
        )
    )
    for profile, definitions in _C_PP_WINDOWS_UTF8_MACROS.items():
        macros.extend((profile, name, value) for name, value in definitions)
    forced_includes = (("DOOM_TREE_I386", "/kernel/doom/dglibc_compat.h"),)
    return tuple(include_roots), tuple(macros), forced_includes


_C_PP_I386_MODELED_FLAGS = frozenset(
    {
        "--target=i386-unknown-elf",
        "-m32",
        "-mfpmath=sse",
        "-msse",
        "-msse2",
        "-mstackrealign",
        "-fno-pie",
        "-fno-stack-protector",
        "-nostdlib",
        "-nostdinc",
        "-ffreestanding",
        "-fno-asynchronous-unwind-tables",
        "-fno-unwind-tables",
        "-c",
        "-fno-omit-frame-pointer",
        "-static",
    }
)
_C_PP_COMMON_MODELED_FLAGS = frozenset(
    {
        "-O2",
        "-pedantic",
        "-Werror",
        "-Wall",
        "-Wextra",
        "-Wshadow",
        "-Wpointer-arith",
        "-Wcast-qual",
        "-Wstrict-prototypes",
        "-Wmissing-prototypes",
        "-Wconversion",
        "-Wsign-conversion",
        "-Wwrite-strings",
        "-Wno-gnu-zero-variadic-macro-arguments",
        "-Wno-strict-prototypes",
        "-Wno-implicit-int-conversion",
        "-Wno-sign-conversion",
        "-Wno-unused",
        "-Wno-unused-result",
        "-Wno-implicit-function-declaration",
        "-Wno-sign-compare",
        "-Wno-unused-parameter",
        "-Wno-unused-variable",
        "-Wno-type-limits",
        "-Wno-missing-field-initializers",
        "-I",
        "-D",
        "-include",
    }
)


def _c_preprocessor_unmodeled_flags(
    flags: set[str], profile_flags: frozenset[str] | set[str] = frozenset()
) -> list[str]:
    modeled_flags = set(_C_PP_COMMON_MODELED_FLAGS)
    modeled_flags.update(profile_flags)
    return sorted(
        flag
        for flag in flags
        if flag not in modeled_flags
        and not (flag.startswith("-I") and len(flag) > 2)
        and not (flag.startswith("-D") and len(flag) > 2)
    )


def _validate_hosted_i386_contract_profiles(root: Path) -> None:
    contract_path = root / "toolchain" / "tests" / "cupidc_object" / "hosted.cc"
    try:
        source = contract_path.read_text(encoding="utf-8")
    except OSError as exc:
        raise AuditError(
            "CupidC hosted i386 source-profile contract is unavailable: "
            f"{contract_path}"
        ) from exc

    array_start = "static const host_tool_source_case_t source_cases[] = {"
    array_end = "};"
    start = source.find(array_start)
    end = source.find(array_end, start + len(array_start))
    if start < 0 or end < 0:
        raise AuditError(
            "CupidC hosted i386 source-profile table shape changed"
        )
    table = source[start:end]
    row_pattern = re.compile(
        r'\{\s*"(?P<source>/[^"]+)"\s*,\s*"(?P<object>/[^"]+)"\s*,\s*'
        r"(?P<kind>HOST_TOOL_SOURCE_C|HOST_TOOL_SOURCE_ASSEMBLY)\s*,\s*"
        r"(?P<gnu>CTOOL_TRUE|CTOOL_FALSE)\s*\}",
        re.DOTALL,
    )
    rows = [
        (
            match.group("source"),
            match.group("kind"),
            match.group("gnu"),
        )
        for match in row_pattern.finditer(table)
    ]
    actual: dict[str, tuple[str, str]] = {}
    for path, kind, gnu_extensions in rows:
        if path in actual:
            raise AuditError(
                f"CupidC hosted i386 source-profile table duplicates {path}"
            )
        actual[path] = (kind, gnu_extensions)
    expected = {
        path: ("HOST_TOOL_SOURCE_C", "CTOOL_FALSE")
        for path in _C_PP_HOSTED_I386_STRICT_CASES
    }
    expected.update(
        {
            path: ("HOST_TOOL_SOURCE_C", "CTOOL_TRUE")
            for path in _C_PP_HOSTED_I386_GNU_CASES
        }
    )
    expected["/toolchain/hosted/i386-linux/start.asm"] = (
        "HOST_TOOL_SOURCE_ASSEMBLY",
        "CTOOL_FALSE",
    )
    if actual != expected:
        missing = sorted(set(expected) - set(actual))
        unexpected = sorted(set(actual) - set(expected))
        changed = sorted(
            path
            for path in set(actual) & set(expected)
            if actual[path] != expected[path]
        )
        raise AuditError(
            "CupidC hosted i386 source-profile rows differ from the checked "
            f"contract: missing={missing!r}, unexpected={unexpected!r}, "
            f"changed={changed!r}"
        )

    emitter_start = source.find(
        "static ctool_status_t emit_hosted_i386_source_with_extensions("
    )
    emitter_end = source.find(
        "\nstatic ctool_status_t emit_hosted_i386_source(",
        emitter_start + 1,
    )
    if emitter_start < 0 or emitter_end < 0:
        raise AuditError("CupidC hosted i386 profile emitter shape changed")
    emitter = source[emitter_start:emitter_end]
    required_emitter_fragments = (
        "pp_request = profile->request;",
        "pp_request.gnu_extensions = gnu_extensions;",
        "ctool_c_preprocess(job, source, &pp_request, &tape)",
        "parse_request.gnu_extensions = gnu_extensions;",
    )
    missing_fragments = [
        fragment
        for fragment in required_emitter_fragments
        if emitter.count(fragment) != 1
    ]
    if missing_fragments:
        raise AuditError(
            "CupidC hosted i386 profile emitter does not forward the checked "
            f"GNU mode: {missing_fragments!r}"
        )
    compile_loop = source[end:]
    if compile_loop.count("source_cases[index].gnu_extensions") != 2:
        raise AuditError(
            "CupidC hosted i386 compile loop does not consume each checked "
            "source profile for both emissions"
        )


def _cupid_toolchain_fixed_point_contract(root: Path) -> dict[str, object]:
    return fixed_point.validate(root, USER_SYSCALL_ABI_PUBLICATION_INPUTS)


def _c_preprocessor_user_wrapper_flags(root: Path) -> str:
    wrapper = root / "tools" / "cupidc_production_compile.py"
    try:
        module = ast.parse(wrapper.read_text(encoding="utf-8"))
    except (OSError, SyntaxError) as error:
        raise AuditError(
            f"CupidC user profile wrapper is unavailable: {error}"
        ) from error
    value = None
    for statement in module.body:
        if isinstance(statement, ast.Assign) and any(
            isinstance(target, ast.Name) and target.id == "USER_I386_ARGUMENTS"
            for target in statement.targets
        ):
            try:
                value = ast.literal_eval(statement.value)
            except (ValueError, TypeError) as error:
                raise AuditError(
                    "CupidC USER_I386_ARGUMENTS is not a literal tuple"
                ) from error
            break
    expected = ("--freestanding", "-I", "/user")
    if value != expected:
        raise AuditError(
            "CupidC user wrapper profile differs from the checked contract: "
            f"expected={expected!r}, actual={value!r}"
        )
    # CupidC targets i386 directly. Feed that implicit target into the common
    # profile validator beside the wrapper's explicit freestanding and include
    # settings.
    return "-m32 -ffreestanding -I /user"


def _validate_c_preprocessor_make_profiles(root: Path, make: str) -> None:
    include_rows, macro_rows, forced_rows = (
        _c_preprocessor_profile_configuration()
    )
    manifest_roots: dict[str, list[str]] = collections.defaultdict(list)
    for profile, path, _ in include_rows:
        manifest_roots[profile].append(path)
    manifest_forced: dict[str, list[str]] = collections.defaultdict(list)
    for profile, path in forced_rows:
        manifest_forced[profile].append(path)

    root_values = _read_evaluated_make_variables(
        root,
        make,
        ("CFLAGS", "CFLAGS_DOOM", "CFLAGS_DOOM_TREE", "OPT"),
    )
    user_wrapper = root / "tools" / "cupidc_production_compile.py"
    if user_wrapper.is_file():
        user_variable = "USER_I386_ARGUMENTS"
        user_flags = _c_preprocessor_user_wrapper_flags(root)
    else:
        # Some focused audit fixtures model the former user Make profile and
        # intentionally omit the production wrapper. Keep those fixtures useful
        # for profile-drift diagnostics while requiring the wrapper in the real
        # production binding validator.
        user_variable = "CFLAGS"
        user_values = _read_evaluated_make_variables(
            root / "user", make, ("CFLAGS",)
        )
        user_flags = user_values["CFLAGS"]
    toolchain_values = _read_evaluated_make_variables(
        root / "toolchain", make, ("CPPFLAGS", "CFLAGS")
    )
    hosted_flags = (
        f"{toolchain_values['CPPFLAGS']} {toolchain_values['CFLAGS']}"
    )
    specifications = (
        ("KERNEL_I386", ".", "CFLAGS", root_values["CFLAGS"]),
        (
            "DOOM_COMPAT_I386",
            ".",
            "CFLAGS_DOOM",
            root_values["CFLAGS_DOOM"],
        ),
        (
            "DOOM_TREE_I386",
            ".",
            "CFLAGS_DOOM_TREE",
            root_values["CFLAGS_DOOM_TREE"],
        ),
        (
            "USER_I386",
            "user",
            user_variable,
            user_flags,
        ),
        (
            "HOSTED_TOOLCHAIN_64",
            "toolchain",
            "CPPFLAGS+CFLAGS",
            hosted_flags,
        ),
        (
            "HOSTED_KERNEL_BRIDGE_64",
            "toolchain",
            "CPPFLAGS+-I../kernel/lang+CFLAGS",
            f"{toolchain_values['CPPFLAGS']} -I../kernel/lang "
            f"{toolchain_values['CFLAGS']}",
        ),
    )
    make_owned_macro_names = {
        "KERNEL_I386": {"DEBUG"},
        "DOOM_COMPAT_I386": set(),
        "DOOM_TREE_I386": {
            "DEFAULT_SAVEGAMEDIR",
            "DOOM_PORT_CUPIDOS",
        },
        "USER_I386": set(),
        "HOSTED_TOOLCHAIN_64": set(),
        "HOSTED_KERNEL_BRIDGE_64": set(),
    }
    manifest_macros: dict[str, dict[str, str]] = collections.defaultdict(dict)
    for profile, name, replacement in macro_rows:
        manifest_macros[profile][name] = replacement
    for profile, directory, variable, expanded in specifications:
        includes, forced, defines, flags = _make_preprocessor_flags(
            expanded, variable
        )
        logical_includes = [
            _make_flag_logical_path(directory, path) for path in includes
        ]
        logical_forced = [
            _make_flag_logical_path(directory, path) for path in forced
        ]
        if logical_includes != manifest_roots[profile]:
            raise AuditError(
                f"CupidC profile {profile} include-root order differs from "
                f"Make {variable}: expected={manifest_roots[profile]!r}, "
                f"actual={logical_includes!r}"
            )
        if logical_forced != manifest_forced[profile]:
            raise AuditError(
                f"CupidC profile {profile} forced includes differ from Make "
                f"{variable}: expected={manifest_forced[profile]!r}, "
                f"actual={logical_forced!r}"
            )
        missing_manifest_macros = sorted(
            make_owned_macro_names[profile] - set(manifest_macros[profile])
        )
        if missing_manifest_macros:
            raise AuditError(
                f"CupidC profile {profile} omits Make-owned macro action(s): "
                f"{missing_manifest_macros!r}"
            )
        expected_defines = {
            name: manifest_macros[profile][name]
            for name in make_owned_macro_names[profile]
        }
        if defines != expected_defines:
            raise AuditError(
                f"CupidC profile {profile} configured macros differ from Make "
                f"{variable}: expected={expected_defines!r}, "
                f"actual={defines!r}"
            )
        hosted_profile = profile in _C_PP_HOSTED_PROFILES
        if hosted_profile:
            required_flags = {"-std=c11"}
        else:
            required_flags = {"-m32", "-ffreestanding"}
            if profile != "USER_I386":
                required_flags.update(("-msse2", "-nostdinc"))
        missing_flags = sorted(required_flags - flags)
        if missing_flags:
            raise AuditError(
                f"CupidC profile {profile} lost target flag(s) in Make "
                f"{variable}: {missing_flags!r}"
            )
        implicit_function_flag = "-Wno-implicit-function-declaration" in flags
        expects_implicit_functions = next(
            policy.implicit_function_declarations == "CTOOL_TRUE"
            for policy in _C_PP_PROFILE_ROWS
            if policy.name == profile
        )
        if implicit_function_flag != expects_implicit_functions:
            raise AuditError(
                f"CupidC profile {profile} implicit-function policy differs "
                f"from Make {variable}: expected="
                f"{expects_implicit_functions!r}, "
                f"actual={implicit_function_flag!r}"
            )
        profile_flags = (
            {"-std=c11"} if hosted_profile else _C_PP_I386_MODELED_FLAGS
        )
        unsupported = _c_preprocessor_unmodeled_flags(flags, profile_flags)
        if unsupported:
            raise AuditError(
                f"CupidC profile {profile} has unmodeled preprocessor flag(s) "
                f"in Make {variable}: {unsupported!r}"
            )

    opt_includes, opt_forced, opt_defines, opt_flags = (
        _make_preprocessor_flags(root_values["OPT"], "OPT")
    )
    opt_unmodeled = _c_preprocessor_unmodeled_flags(opt_flags)
    if opt_includes or opt_forced or opt_defines or opt_unmodeled:
        raise AuditError(
            "CupidC KERNEL_I386 OPT has preprocessor effects: "
            f"includes={opt_includes!r}, forced={opt_forced!r}, "
            f"defines={opt_defines!r}, unsupported={opt_unmodeled!r}"
        )


def _c_preprocessor_deferred_reason(path: str) -> str:
    external_header_units = {
        "/toolchain/ctool_host.cc",
        "/toolchain/cupidbuild.cc",
        "/toolchain/cupidbuild_host.cc",
        "/toolchain/cupidbuild_main.cc",
        "/toolchain/cupidasm_main.cc",
        "/toolchain/cupiddis_main.cc",
        "/toolchain/cupidc_main.cc",
        "/toolchain/cupidld_main.cc",
        "/toolchain/cupidobj_main.cc",
    }
    if path not in external_header_units and not path.startswith(
        "/toolchain/tests/"
    ):
        raise AuditError(
            f"CupidC hosted deferral is not an external runtime unit: {path}"
        )
    return "external system headers/runtime block hosted CupidC preprocessing"


def _c_preprocessor_require_exact_paths(
    label: str, actual: list[str], expected: tuple[str, ...]
) -> None:
    if tuple(sorted(actual)) != tuple(sorted(expected)):
        missing = sorted(set(expected) - set(actual))
        unexpected = sorted(set(actual) - set(expected))
        raise AuditError(
            f"CupidC active preprocessing {label} changed; "
            f"missing={missing!r}, unexpected={unexpected!r}"
        )


def _validate_user_syscall_abi_transform(
    directory: str,
    transform: dict[str, object],
) -> None:
    if transform.get("tools") == ["cupid_builder"]:
        inputs = transform.get("inputs", [])
        seed_inputs = [
            path for path in inputs
            if path not in {*USER_SYSCALL_ABI_SOURCE_INPUTS, "user/Makefile"}
        ] if isinstance(inputs, list) else []
        _validate_cupidbuild_user_abi_delivery([transform], seed_inputs=seed_inputs)
        if directory != "user":
            raise AuditError("CupidBuild user syscall ABI verifier directory differs")
        return
    expected_inputs = [
        *USER_SYSCALL_ABI_AUDIT_INPUTS,
        "user/Makefile",
    ]
    if (
        directory != "user"
        or transform.get("output") != "user/test-syscall-abi"
        or transform.get("operation") != "verify_user_syscall_abi"
        or transform.get("tools")
        != [
            "cupid_assembler",
            "cupid_c_compiler",
            "cupid_c_contract",
            "cupid_linker",
            "host_python",
        ]
    ):
        raise AuditError(
            "user syscall ABI verifier differs from its checked "
            "target, operation, or tool contract"
        )
    inputs = transform.get("inputs")
    if inputs != expected_inputs:
        actual_inputs = (
            inputs
            if isinstance(inputs, list)
            and all(isinstance(path, str) for path in inputs)
            else []
        )
        missing = sorted(set(expected_inputs) - set(actual_inputs))
        unexpected = sorted(set(actual_inputs) - set(expected_inputs))
        raise AuditError(
            "user syscall ABI verifier inputs changed; "
            f"missing={missing!r}, unexpected={unexpected!r}; "
            f"expected={expected_inputs!r}, actual={inputs!r}"
        )
    recipe = transform.get("recipe")
    if recipe != ["$(USER_SYSCALL_ABI)"]:
        raise AuditError(
            "user syscall ABI verifier recipe changed; "
            f"expected=['$(USER_SYSCALL_ABI)'], actual={recipe!r}"
        )
    markers = _c_preprocessor_recipe_markers(
        transform,
        {"USER_SYSCALL_ABI"},
    )
    if markers != collections.Counter({"USER_SYSCALL_ABI": 1}):
        raise AuditError(
            f"user syscall ABI verifier recipe marker changed; actual={dict(markers)!r}"
        )


def _validate_cupidbuild_user_abi_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    deliveries = [
        row for row in transforms
        if row.get("output") == "user/test-syscall-abi"
        or row.get("operation") == "verify_user_syscall_abi"
    ]
    if len(deliveries) != 1:
        raise AuditError("CupidBuild user syscall ABI verifier must appear exactly once")
    manifest_paths = [path for path in seed_inputs if path.endswith("/manifest.json")]
    if len(manifest_paths) != 1 or len(seed_inputs) != 8 or len(set(seed_inputs)) != 8:
        raise AuditError("CupidBuild user syscall ABI verifier seed closure differs")
    manifest = manifest_paths[0]
    parent = posixpath.dirname(manifest) + "/"
    suffixes = [suffix for suffix in ("elf", "exe")
                if parent + "cupidbuild." + suffix in seed_inputs]
    if len(suffixes) != 1:
        raise AuditError("CupidBuild user syscall ABI verifier execution cohort differs")
    cohort = {manifest, *(
        parent + role + "." + suffixes[0]
        for role in ("cupidasm", "cupidc", "cupiddis", "cupidld", "cupidobj", "cupidbuild")
    )}
    releases = set(seed_inputs) - cohort
    if len(cohort) != 7 or not cohort.issubset(seed_inputs) or len(releases) != 1:
        raise AuditError("CupidBuild user syscall ABI verifier complete cohort differs")
    expected = {*USER_SYSCALL_ABI_SOURCE_INPUTS, *seed_inputs, "user/Makefile"}
    transform = deliveries[0]
    inputs = transform.get("inputs", [])
    recipe = [
        "$(PRODUCTION_SEED_DIRECTORY)cupidbuild.$(PRODUCTION_SEED_SUFFIX) "
        'verify-user-abi --root "$(abspath ..)"'
    ]
    if (
        transform.get("output") != "user/test-syscall-abi"
        or transform.get("operation") != "verify_user_syscall_abi"
        or transform.get("tools") != ["cupid_builder"]
        or transform.get("recipe") != recipe
        or not isinstance(inputs, list) or set(inputs) != expected
        or len(inputs) != len(expected)
        or transform.get("order_only_inputs", [])
    ):
        raise AuditError(
            "CupidBuild user syscall ABI verifier requires six declarations, "
            "the selected complete seed cohort, Makefile and the native recipe"
        )


def _toolchain_contract_cupidc_ownership_inputs(
    models: list[BuildModel],
) -> set[str]:
    evidence: set[str] = set()
    allowed = set(TOOLCHAIN_CONTRACT_LINUX_INPUTS) | {"toolchain/hosted/sdk_stage_link.cc"}
    for model in models:
        if model.directory != "toolchain":
            continue
        for transform in model.transforms:
            if (
                transform.get("output")
                != "toolchain/build/cupidc-contracts/manifest.json"
                or transform.get("operation") != "generate_toolchain_manifest"
                or transform.get("tools") != TOOLCHAIN_MANIFEST_BUILD_TOOLS
            ):
                continue
            inputs = transform.get("inputs")
            if not isinstance(inputs, list):
                continue
            evidence.update(
                path
                for path in inputs
                if isinstance(path, str)
                and path in allowed
                and _language(path) == "cupid_c"
            )
    return evidence


def _toolchain_contract_cupidasm_ownership_inputs(
    models: list[BuildModel],
) -> set[str]:
    evidence: set[str] = set()
    observed: set[str] = set()
    allowed = set(TOOLCHAIN_CONTRACT_CUPIDASM_OWNERSHIP_INPUTS)
    found_manifest = False
    for model in models:
        if model.directory != "toolchain":
            continue
        for transform in model.transforms:
            if (
                transform.get("output")
                != "toolchain/build/cupidc-contracts/manifest.json"
                or transform.get("operation") != "generate_toolchain_manifest"
                or transform.get("tools") != TOOLCHAIN_MANIFEST_BUILD_TOOLS
            ):
                continue
            found_manifest = True
            inputs = transform.get("inputs")
            if not isinstance(inputs, list):
                continue
            observed.update(
                path
                for path in inputs
                if isinstance(path, str)
                and path.startswith("toolchain/hosted/")
                and Path(path).suffix.lower() in {".asm", ".s"}
            )
            evidence.update(
                path
                for path in inputs
                if isinstance(path, str) and path in allowed
            )
    if found_manifest and observed != allowed:
        missing = sorted(allowed - observed)
        unexpected = sorted(observed - allowed)
        raise AuditError(
            "Toolchain contract CupidASM startup ownership differs: "
            f"missing={missing!r}, unexpected={unexpected!r}"
        )
    return evidence


def _validate_native_user_tools_transform(
    directory: str,
    transform: dict[str, object],
) -> None:
    expected_recipe = [
        "$(MAKE) -C ../toolchain build/cupidc.exe build/cupidld.exe"
    ]
    if (
        directory != "user"
        or transform.get("output") != "user/native-user-tools"
        or transform.get("operation") != "recursive_make"
        or transform.get("tools") != ["make"]
        or transform.get("inputs") != []
        or transform.get("recipe") != expected_recipe
    ):
        raise AuditError(
            "native Windows user-tool prerequisite differs from its checked "
            "recursive build contract"
        )


def _validate_iso_pattern_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str]
) -> None:
    deliveries = [
        transform for transform in transforms
        if transform.get("output") == "test_iso/fixtures/big.bin"
    ]
    if len(deliveries) != 1:
        raise AuditError("ISO pattern delivery must appear exactly once")
    delivery = deliveries[0]
    expected_inputs = {"Makefile", "test_iso/big_pattern.asm", *seed_inputs}
    inputs = delivery.get("inputs")
    expected_recipe = [
        "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
        "$(PRODUCTION_SEED_SUFFIX) assemble-iso-pattern \\",
        '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
        '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
        "--source $< --output $@",
    ]
    if (
        delivery.get("operation") != "assemble_flat_binary"
        or delivery.get("tools")
        != ["cupid_assembler", "cupid_disassembler", "cupid_builder"]
        or delivery.get("recipe") != expected_recipe
        or not isinstance(inputs, list)
        or len(inputs) != len(expected_inputs)
        or set(inputs) != expected_inputs
        or inputs[0] != "test_iso/big_pattern.asm"
        or delivery.get("order_only_inputs")
    ):
        raise AuditError(
            "ISO pattern delivery differs from its checked operation, tools, "
            "recipe, content inputs, or independent scheduling contract"
        )


_DISK_IMAGE_RECIPE = [
    "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
    '$(PRODUCTION_SEED_SUFFIX) image --root "$(CURDIR)" \\',
    "--seed-release $(PRODUCTION_SEED_RELEASE) --seed-manifest $(PRODUCTION_SEED_MANIFEST) \\",
    '--image "$(OS_IMAGE)" --bootloader "$(BOOTLOADER)" --kernel "$(KERNEL)" \\',
    "--hdd-mb $(HDD_MB) --fat-start-lba $(FAT_START_LBA) \\",
    "--stage test_iso/hello.iso:/hello.iso --wads $(WAD_SRCS)",
]


def _validate_disk_image_delivery(
    transforms: list[dict[str, object]], *, seed_inputs: list[str],
) -> None:
    deliveries = [
        transform for transform in transforms if transform.get("output") == "cupidos.img"
    ]
    if len(deliveries) != 1:
        raise AuditError("Disk image delivery must appear exactly once")
    delivery = deliveries[0]
    inputs = delivery.get("inputs")
    recipe = delivery.get("recipe")
    expected_inputs = {
        "verify-artifact-sizes", "boot/boot.bin", "kernel/kernel.bin", "test_iso/hello.iso",
        "Makefile", *seed_inputs,
    }
    if (
        delivery.get("operation") != "package_disk_image"
        or delivery.get("tools") != ["cupid_builder", "cupid_object"]
        or not isinstance(recipe, list)
        or any(not isinstance(row, str) for row in recipe)
        or _recipe_tokens(recipe) != _recipe_tokens(_DISK_IMAGE_RECIPE)
        or not isinstance(inputs, list)
        or len(inputs) != len(expected_inputs)
        or set(inputs) != expected_inputs
        or delivery.get("order_only_inputs")
    ):
        raise AuditError("Disk image delivery differs from its checked command or content inputs")


_ISO_IMAGE_RECIPE = [
    "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
    "$(PRODUCTION_SEED_SUFFIX) publish-iso-fixture \\",
    '--root "$(CURDIR)" --manifest $(ISO_FIXTURE_MANIFEST) \\',
    '--fixtures test_iso/fixtures --output $@ \\',
    '--linux-manifest $(BOOTSTRAP_SEED_MANIFEST) \\',
    '--windows-manifest $(BOOTSTRAP_WINDOWS_SEED_MANIFEST) \\',
    '--seed-release $(PRODUCTION_SEED_RELEASE)',
]


def _validate_iso_image_delivery(
    transforms: list[dict[str, object]], *, pair_inputs: list[str], fixture_inputs: list[str],
) -> None:
    if (len(pair_inputs) != 15 or len(set(pair_inputs)) != 15
            or len(fixture_inputs) != len(set(fixture_inputs))):
        raise AuditError("ISO image context requires a complete distinct pair and fixture inventory")
    deliveries = [transform for transform in transforms
                  if transform.get("output") == "test_iso/hello.iso"]
    if len(deliveries) != 1:
        raise AuditError("ISO image delivery must appear exactly once")
    delivery = deliveries[0]
    inputs = delivery.get("inputs")
    recipe = delivery.get("recipe")
    expected = {"Makefile", *pair_inputs, *fixture_inputs}
    if (delivery.get("operation") != "package_iso9660_image"
            or delivery.get("tools") != ["cupid_builder", "cupid_object"]
            or not isinstance(recipe, list) or any(not isinstance(row, str) for row in recipe)
            or _recipe_tokens(recipe) != _recipe_tokens(_ISO_IMAGE_RECIPE)
            or not isinstance(inputs, list) or len(inputs) != len(expected)
            or set(inputs) != expected or delivery.get("order_only_inputs")):
        raise AuditError("ISO image delivery differs from its retained command, complete content inputs or release context")


def _validate_iso_image_make_binding(root: Path, make: str) -> tuple[list[str], list[str]]:
    values = _read_evaluated_make_variables(root, make, (
        "BOOTSTRAP_SEED_MANIFEST", "BOOTSTRAP_WINDOWS_SEED_MANIFEST",
        "PRODUCTION_SEED_MANIFEST", "PRODUCTION_SEED_SUFFIX", "PRODUCTION_SEED_RELEASE",
        "ISO_LINUX_SEED_DIRECTORY", "ISO_WINDOWS_SEED_DIRECTORY", "ISO_PUBLICATION_SEED_INPUTS",
        "ISO_FIXTURE_MANIFEST", "ISO_FIXTURE_RELATIVE", "TEST_ISO_FIXTURES",
    ))
    linux = values["BOOTSTRAP_SEED_MANIFEST"]
    windows = values["BOOTSTRAP_WINDOWS_SEED_MANIFEST"]
    release = values["PRODUCTION_SEED_RELEASE"]
    suffix = values["PRODUCTION_SEED_SUFFIX"]
    tools = ("cupidasm", "cupidc", "cupiddis", "cupidld", "cupidobj", "cupidbuild")
    directories = {"elf": (posixpath.dirname(linux) or ".") + "/",
                   "exe": (posixpath.dirname(windows) or ".") + "/"}
    pair = [linux, windows, release,
            *[directories["elf"] + tool + ".elf" for tool in tools],
            *[directories["exe"] + tool + ".exe" for tool in tools]]
    if (not linux or not windows or not release or suffix not in ("elf", "exe")
            or len(set(pair)) != 15
            or values["PRODUCTION_SEED_MANIFEST"] != (windows if suffix == "exe" else linux)
            or values["ISO_LINUX_SEED_DIRECTORY"] != directories["elf"]
            or values["ISO_WINDOWS_SEED_DIRECTORY"] != directories["exe"]
            or values["ISO_PUBLICATION_SEED_INPUTS"].split() != sorted(pair)
            or values["ISO_FIXTURE_MANIFEST"] != "test_iso/fixtures.manifest"):
        raise AuditError("ISO image Make binding differs from the complete selected execution and paired release context")
    try:
        names = (root / "test_iso/fixtures.manifest").read_text(encoding="ascii").splitlines()
    except (OSError, UnicodeError) as error:
        raise AuditError(f"ISO fixture manifest cannot supply its content inventory: {error}") from error
    if (not names or len(names) > 512 or len(set(names)) != len(names)
            or any(not re.fullmatch(r"[A-Za-z0-9._/-]+", name)
                   or name.startswith("/") or name.endswith("/")
                   or any(part in ("", ".", "..") for part in name.split("/")) for name in names)
            or values["ISO_FIXTURE_RELATIVE"].split() != names):
        raise AuditError("ISO fixture Make inventory differs from its portable manifest paths")
    fixtures = ["test_iso/fixtures", "test_iso/fixtures.manifest",
                *["test_iso/fixtures/" + name for name in names]]
    if values["TEST_ISO_FIXTURES"].split() != sorted(fixtures):
        raise AuditError("ISO fixture Make content closure differs from its manifest and retained tree")
    return sorted(pair), sorted(fixtures)


_KERNEL_FLATTEN_RECIPE = [
    "$(PRODUCTION_SEED_DIRECTORY)cupidbuild."
    "$(PRODUCTION_SEED_SUFFIX) flatten-kernel \\",
    '--seed-manifest $(PRODUCTION_SEED_MANIFEST) --root "$(CURDIR)" \\',
    '--seed-release $(PRODUCTION_SEED_RELEASE) \\',
    "--input-manifest $(CUPIDDIS_PRODUCTION_INPUT_MANIFEST) \\",
    "--output $(KERNEL)",
]
_KERNEL_FLATTEN_TOOLS = [
    "cupid_builder",
    "cupid_disassembler",
    "cupid_object",
]


def _validate_kernel_flatten_transform(
    transform: dict[str, object],
    *,
    code_inputs: list[str],
    input_manifest: str,
    seed_inputs: list[str],
) -> None:
    inputs = transform.get("inputs")
    actual_inputs = inputs if isinstance(inputs, list) else []
    expected_inputs = {
        "Makefile",
        input_manifest,
        *code_inputs,
        *seed_inputs,
    }
    missing = sorted(expected_inputs - set(actual_inputs))
    unexpected = sorted(set(actual_inputs) - expected_inputs)
    duplicate_inputs = sorted(
        path
        for path, count in collections.Counter(actual_inputs).items()
        if count != 1
    )
    if (
        transform.get("output") != "kernel/kernel.bin"
        or transform.get("operation") != "extract_raw_binary"
        or transform.get("tools") != _KERNEL_FLATTEN_TOOLS
        or transform.get("recipe") != _KERNEL_FLATTEN_RECIPE
        or missing
        or unexpected
        or duplicate_inputs
    ):
        raise AuditError(
            "kernel flatten delivery differs from its checked target, "
            "operation, tool, recipe, or input contract; "
            f"missing={missing!r}, unexpected={unexpected!r}, "
            f"duplicates={duplicate_inputs!r}"
        )


def _validate_kernel_flatten_delivery(
    root: Path,
    make: str,
    transforms: list[dict[str, object]],
) -> None:
    values = _read_evaluated_make_variables(
        root,
        make,
        (
            "KERNEL",
            "PRODUCTION_SEED_MANIFEST",
            "PRODUCTION_SEED_RELEASE",
            "PRODUCTION_SEED_DIRECTORY",
            "PRODUCTION_SEED_SUFFIX",
            "PRODUCTION_SEED_INPUTS",
            "CUPIDDIS_PRODUCTION_INPUT_MANIFEST",
            "CUPIDDIS_PRODUCTION_INPUTS",
        ),
    )
    if values["KERNEL"] != "kernel/kernel.bin":
        raise AuditError(
            f"kernel flatten Make target changed: {values['KERNEL']!r}"
        )
    input_manifest = values["CUPIDDIS_PRODUCTION_INPUT_MANIFEST"]
    if input_manifest != "bootstrap/cupiddis-production-inputs.txt":
        raise AuditError(
            f"kernel flatten input manifest changed: {input_manifest!r}"
        )
    code_inputs = values["CUPIDDIS_PRODUCTION_INPUTS"].split()
    if not code_inputs or len(code_inputs) != len(set(code_inputs)):
        raise AuditError(
            "kernel flatten Make input cohort is empty or contains duplicates"
        )
    try:
        manifest_inputs = (
            (root / input_manifest).read_text(encoding="utf-8").splitlines()
        )
    except OSError as error:
        raise AuditError(
            f"kernel flatten input manifest is unavailable: {error}"
        ) from error
    if manifest_inputs != code_inputs or len(manifest_inputs) != len(
        set(manifest_inputs)
    ):
        raise AuditError(
            "kernel flatten input manifest differs from the distinct Make input cohort"
        )
    if manifest_inputs[-2:] != [
        "kernel/kernel.elf.pass1",
        "kernel/kernel.elf",
    ]:
        raise AuditError(
            "kernel flatten input manifest lost the two linked kernel identities"
        )

    seed_manifest = values["PRODUCTION_SEED_MANIFEST"]
    seed_directory = values["PRODUCTION_SEED_DIRECTORY"]
    seed_suffix = values["PRODUCTION_SEED_SUFFIX"]
    seed_inputs = values["PRODUCTION_SEED_INPUTS"].split()
    expected_seed_inputs = [
        seed_manifest,
        values["PRODUCTION_SEED_RELEASE"],
        *[
            f"{seed_directory}{tool}.{seed_suffix}"
            for tool in (
                "cupidasm",
                "cupidc",
                "cupiddis",
                "cupidld",
                "cupidobj",
                "cupidbuild",
            )
        ],
    ]
    if seed_inputs != expected_seed_inputs or len(seed_inputs) != len(
        set(seed_inputs)
    ):
        raise AuditError(
            "kernel flatten production seed closure differs from its "
            "manifest-derived trust unit"
        )

    deliveries = [
        transform
        for transform in transforms
        if transform.get("output") == "kernel/kernel.bin"
    ]
    if len(deliveries) != 1:
        raise AuditError(
            f"kernel flatten delivery must appear exactly once; found {len(deliveries)}"
        )
    _validate_kernel_flatten_transform(
        deliveries[0],
        code_inputs=code_inputs,
        input_manifest=input_manifest,
        seed_inputs=seed_inputs,
    )


_CUPIDOBJ_INSTALL_SOURCE_DELIVERIES = {
    "kernel/util/bin_programs_gen.cc": (
        "$(CUPIDOBJ_APPS) install-source bin --bin $(BIN_CC_SRCS) "
        '--headers $(BIN_HDR_SRCS) --browser $(BROWSER_SUB_SRCS) -o "$(CURDIR)/$@"',
        collections.Counter(
            {
                "CUPIDOBJ_APPS": 1,
                "CURDIR": 1,
                "BIN_CC_SRCS": 1,
                "BIN_HDR_SRCS": 1,
                "BROWSER_SUB_SRCS": 1,
            }
        ),
    ),
    "kernel/util/docs_programs_gen.cc": (
        "$(CUPIDOBJ) install-source docs --ctxt $(DOC_CTXT_SRCS) "
        "--doc-assets $(DOC_ASSET_SRCS) --home-assets "
        "$(HOME_ASSET_SRCS) -o $@",
        collections.Counter(
            {
                "CUPIDOBJ": 1,
                "DOC_CTXT_SRCS": 1,
                "DOC_ASSET_SRCS": 1,
                "HOME_ASSET_SRCS": 1,
            }
        ),
    ),
    "kernel/util/demos_programs_gen.cc": (
        "$(CUPIDOBJ) install-source demos --demos $(DEMO_ASM_SRCS) -o $@",
        collections.Counter({"CUPIDOBJ": 1, "DEMO_ASM_SRCS": 1}),
    ),
}


def _cupidobj_install_source_expected_content(
    transforms: list[dict[str, object]],
) -> dict[str, set[str]]:
    wrapped_text: set[str] = set()
    wrapped_binary: set[str] = set()
    for transform in transforms:
        operation = transform.get("operation")
        if operation not in {
            "wrap_text_as_elf32_relocatable",
            "wrap_binary_as_elf32_relocatable",
        }:
            continue
        inputs = transform.get("inputs")
        if not isinstance(inputs, list):
            continue
        destination = (
            wrapped_text
            if operation == "wrap_text_as_elf32_relocatable"
            else wrapped_binary
        )
        destination.update(path for path in inputs if isinstance(path, str))

    bin_content = {
        path
        for path in wrapped_text
        if (path.startswith("src/apps/bin/") and path.endswith((".cc", ".h")))
    }
    documents = {
        path
        for path in wrapped_text
        if path.startswith("cupidos-txt/") and path.endswith(".CTXT")
    }
    demos = {
        path
        for path in wrapped_text
        if path.startswith("demos/") and path.endswith(".asm")
    }
    assets = {
        "image.bmp",
        "snail.bmp",
        "test.png",
        "file_example_JPG_1MB.jpg",
    }
    missing_assets = sorted(assets - wrapped_binary)
    if missing_assets:
        raise AuditError(
            f"CupidObj install-source asset wraps changed; missing={missing_assets!r}"
        )
    return {
        "kernel/util/bin_programs_gen.cc": bin_content,
        "kernel/util/docs_programs_gen.cc": documents | assets,
        "kernel/util/demos_programs_gen.cc": demos,
    }


def _validate_cupidobj_install_source_delivery(
    directory: str,
    transform: dict[str, object],
    expected_content: set[str],
) -> None:
    output = str(transform.get("output", "<unknown>"))
    contract = _CUPIDOBJ_INSTALL_SOURCE_DELIVERIES.get(output)
    expected_recipe = [contract[0]] if contract is not None else None
    if (
        directory != "."
        or contract is None
        or transform.get("operation") != "generate_install_source"
        or transform.get("tools") != ["cupid_object", "cupid_builder"]
        or transform.get("recipe") != expected_recipe
    ):
        raise AuditError(
            "CupidObj install-source delivery differs from its checked "
            "target, operation, tool, or recipe contract"
        )
    inputs = transform.get("inputs")
    if not isinstance(inputs, list):
        raise AuditError("CupidObj install-source delivery inputs are absent")
    required_inputs = {
        "Makefile",
        *WINDOWS_PRODUCTION_SEED_INPUTS,
    }
    if output == "kernel/util/bin_programs_gen.cc":
        required_inputs.add("bootstrap/host/source-paths.txt")
    missing_inputs = sorted(required_inputs - set(inputs))
    if missing_inputs:
        raise AuditError(
            f"CupidObj install-source delivery lost checked inputs: {missing_inputs!r}"
        )
    content_inputs = [path for path in inputs if path not in required_inputs]
    if len(content_inputs) != len(set(content_inputs)):
        raise AuditError(
            "CupidObj install-source delivery has duplicate content inputs"
        )
    content_set = set(content_inputs)
    if output == "kernel/util/bin_programs_gen.cc":
        programs = {
            path
            for path in content_set
            if path.startswith("src/apps/bin/")
            and path.count("/") == 3
            and path.endswith(".cc")
        }
        headers = {
            path
            for path in content_set
            if path.startswith("src/apps/bin/")
            and path.count("/") == 3
            and path.endswith(".h")
        }
        browser = {
            path
            for path in content_set
            if path.startswith("src/apps/bin/browser/") and path.endswith(".cc")
        }
        expected_headers = {path.lstrip("/") for path in _C_PP_NON_ROOT_HEADERS}
        content_valid = (
            len(programs) == _C_PP_ACTIVE_COUNTS["CUPID_RUNTIME"]
            and headers == expected_headers
            and len(browser) == BROWSER_FRAGMENT_COUNT
            and content_set == programs | headers | browser
        )
    elif output == "kernel/util/docs_programs_gen.cc":
        documents = {
            path
            for path in content_set
            if path.startswith("cupidos-txt/") and path.endswith(".CTXT")
        }
        assets = {
            "image.bmp",
            "snail.bmp",
            "test.png",
            "file_example_JPG_1MB.jpg",
        }
        content_valid = (
            len(documents) == 25
            and assets.issubset(content_set)
            and content_set == documents | assets
        )
    else:
        demos = {
            path
            for path in content_set
            if path.startswith("demos/") and path.endswith(".asm")
        }
        content_valid = len(demos) == 22 and content_set == demos
    if not content_valid:
        raise AuditError(
            "CupidObj install-source delivery content inputs changed for "
            f"{output}: {sorted(content_set)!r}"
        )
    if content_set != expected_content:
        missing_content = sorted(expected_content - content_set)
        unexpected_content = sorted(content_set - expected_content)
        raise AuditError(
            "CupidObj install-source delivery content inputs changed for "
            f"{output}: missing={missing_content!r}, "
            f"unexpected={unexpected_content!r}"
        )
    expected_markers = contract[1]
    markers = _c_preprocessor_recipe_markers(transform, set(expected_markers))
    if markers != expected_markers:
        raise AuditError(
            "CupidObj install-source delivery recipe markers changed; "
            f"actual={dict(markers)!r}"
        )


def _c_preprocessor_active_cases_manifest(
    audit: dict[str, object],
) -> CPreprocessorActiveCasesManifest:
    sources = audit.get("sources")
    if not isinstance(sources, list):
        raise AuditError(
            "CupidC active preprocessing source inventory is absent"
        )
    source_entries: dict[str, dict[str, object]] = {}
    for entry in sources:
        if not isinstance(entry, dict) or "path" not in entry:
            raise AuditError(
                "CupidC active preprocessing source inventory is malformed"
            )
        path = str(entry["path"])
        if path in source_entries:
            raise AuditError(
                f"CupidC active preprocessing source is duplicated: {path}"
            )
        source_entries[path] = entry

    root_build = audit.get("build")
    supplemental = audit.get("supplemental_builds")
    if not isinstance(root_build, dict) or not isinstance(supplemental, list):
        raise AuditError(
            "CupidC active preprocessing build inventory is absent"
        )
    builds: list[dict[str, object]] = [root_build]
    for build in supplemental:
        if not isinstance(build, dict):
            raise AuditError(
                "CupidC active preprocessing supplemental build is malformed"
            )
        builds.append(build)

    active_by_profile: dict[str, list[str]] = {
        profile.name: [] for profile in _C_PP_PROFILE_ROWS
    }
    generated: list[str] = []
    include_only: list[str] = []
    non_roots: list[str] = []
    deferred_hosted: list[str] = []
    seen_directories: set[str] = set()

    for build in builds:
        directory = str(build.get("directory", ""))
        if directory in seen_directories:
            raise AuditError(
                f"CupidC active preprocessing build is duplicated: {directory!r}"
            )
        seen_directories.add(directory)
        transforms = build.get("transforms")
        if not isinstance(transforms, list):
            raise AuditError(
                f"CupidC active preprocessing transforms are absent for {directory!r}"
            )
        has_install_source_delivery = any(
            isinstance(transform, dict)
            and transform.get("output") in _CUPIDOBJ_INSTALL_SOURCE_DELIVERIES
            for transform in transforms
        )
        install_source_content = (
            _cupidobj_install_source_expected_content(transforms)
            if directory == "." and has_install_source_delivery
            else {}
        )
        for transform_value in sorted(
            transforms,
            key=lambda item: (
                str(item.get("output", "")) if isinstance(item, dict) else ""
            ),
        ):
            if not isinstance(transform_value, dict):
                raise AuditError(
                    f"CupidC active preprocessing transform is malformed in "
                    f"{directory!r}"
                )
            transform = transform_value
            operation = str(transform.get("operation", ""))
            tools = transform.get("tools")
            output = str(transform.get("output", ""))
            if (
                directory == "toolchain"
                and output == "toolchain/build/cupidc-contracts/manifest.json"
            ):
                inputs = transform.get("inputs")
                if (
                    operation != "generate_toolchain_manifest"
                    or tools != TOOLCHAIN_MANIFEST_BUILD_TOOLS
                    or not isinstance(inputs, list)
                    or not all(isinstance(path, str) for path in inputs)
                ):
                    raise AuditError(
                        "CupidC contract cohort transform differs from "
                        "the checked manifest-author build contract"
                    )
                closure_roots = [
                    _c_preprocessor_logical_path(path)
                    for path in inputs
                    if _language(path) in {"c", "cupid_c"}
                    and path not in USER_SYSCALL_ABI_SOURCE_INPUTS
                    and path not in HOST_BOOTSTRAP_INPUTS
                    and path
                    != "toolchain/tests/bootstrap/artifact_size_policy_contract.cc"
                ]
                expected_closure = (
                    _C_PP_HOSTED_I386_STRICT_CASES
                    + _C_PP_HOSTED_I386_GNU_CASES
                    + _C_PP_TOOLCHAIN_CONTRACT_CASES
                    + ("/toolchain/hosted/i386-windows/windows_utf8.cc",)
                    + tuple(
                        path
                        for path in _C_PP_HOSTED_I386_WINDOWS_CASES
                        if path not in _C_PP_HOSTED_I386_STRICT_CASES
                    )
                )
                _c_preprocessor_require_exact_paths(
                    "toolchain contract closure",
                    closure_roots,
                    expected_closure,
                )
                required_inputs = {
                    *TOOLCHAIN_CONTRACT_LINUX_INPUTS,
                    *TOOLCHAIN_MANIFEST_WINDOWS_SEED_INPUTS,
                    *HOST_BOOTSTRAP_INPUTS,
                    "link.ld",
                    "toolchain/hosted/i386-linux/start.asm",
                    "toolchain/hosted/i386-windows/start.asm",
                    "toolchain/Makefile",
                    "tools/bootstrap_toolchain.py",
                    "tools/cupidc_toolchain_contracts.py",
                    "tools/__init__.py",
                    "tools/bootstrap_user_abi.py",
                    "tools/bootstrap_stage_release.py",
                    "tools/seed_release_identity.py",
                    "bootstrap/seeds/release.json",
                }
                missing_inputs = sorted(required_inputs - set(inputs))
                if missing_inputs:
                    raise AuditError(
                        "CupidC contract cohort lost checked inputs: "
                        f"{missing_inputs!r}"
                    )
                recipe = transform.get("recipe")
                normalized_recipe = " ".join(
                    token
                    for token in "\n".join(
                        recipe if isinstance(recipe, list) else []
                    ).split()
                    if token != "\\"
                )
                expected_recipe = (
                    '$(SDK_MAKE) -C .. -f bootstrap/host/Makefile sdk TARGET_OS=linux OUTPUT="toolchain/$(CONTRACT_DIR)"'
                )
                if (
                    not isinstance(recipe, list)
                    or not all(isinstance(line, str) for line in recipe)
                    or normalized_recipe != expected_recipe
                ):
                    raise AuditError(
                        "CupidC contract cohort recipe no longer invokes the "
                        "checked fixed-point builder"
                    )
                for logical in expected_closure:
                    entry = source_entries.get(logical[1:])
                    if entry is None or entry.get("origin") != "tracked":
                        raise AuditError(
                            "CupidC hosted i386 closure source is not tracked: "
                            f"{logical}"
                        )
                active_by_profile["HOSTED_I386_LINUX"].extend(
                    tuple(
                        path
                        for path in (
                            _C_PP_HOSTED_I386_STRICT_CASES
                            + _C_PP_TOOLCHAIN_CONTRACT_CASES
                        )
                        if path not in _C_PP_HOSTED_BRIDGE_CASES
                        and path
                        != "/toolchain/tests/hosted_i386_windows_contract.cc"
                        and not (
                            path in ("/toolchain/contract_parse_internal.cc",
                                     "/toolchain/artifact_size_policy.cc")
                            and path in active_by_profile["HOSTED_I386_LINUX"]
                        )
                    )
                )
                active_by_profile["HOSTED_I386_WINDOWS"].extend(
                    _C_PP_HOSTED_I386_WINDOWS_CASES
                )
                for profile, cases in _C_PP_WINDOWS_UTF8_CASES.items():
                    active_by_profile[profile].extend(cases)
                active_by_profile["FREESTANDING_I386"].append(
                    "/toolchain/tests/hosted_i386_windows_contract.cc"
                )
                active_by_profile["HOSTED_I386_KERNEL_BRIDGE"].extend(
                    sorted(_C_PP_HOSTED_BRIDGE_CASES)
                )
                active_by_profile["HOSTED_I386_LINUX_GNU"].extend(
                    _C_PP_HOSTED_I386_GNU_CASES
                )
                continue
            if operation == "verify_toolchain_manifest":
                expected_tools = ["cupid_builder"]
                inputs = transform.get("inputs")
                if (
                    directory != "toolchain"
                    or output != "toolchain/all"
                    or tools != expected_tools
                    or transform.get("recipe")
                    != ["$(TOOLCHAIN_MANIFEST_CONTRACT)"]
                    or not isinstance(inputs, list)
                    or not all(isinstance(path, str) for path in inputs)
                    or len(inputs)
                    != len(TOOLCHAIN_MANIFEST_CONTRACT_TRANSFORM_INPUTS)
                    or set(inputs)
                    != TOOLCHAIN_MANIFEST_CONTRACT_TRANSFORM_INPUTS
                ):
                    raise AuditError(
                        "Cupid Toolchain manifest contract transform differs "
                        "from the checked build contract"
                    )
                contract_source = (
                    "toolchain/tests/toolchain_manifest_contract.cc"
                )
                entry = source_entries.get(contract_source)
                if entry is None or entry.get("origin") != "tracked":
                    raise AuditError(
                        "Cupid Toolchain manifest contract source is not tracked"
                    )
                continue
            if operation == "verify_artifact_size_policy":
                expected_tools = ["cupid_builder"]
                inputs = transform.get("inputs")
                if (
                    directory != "."
                    or output != "verify-artifact-sizes"
                    or tools != expected_tools
                    or transform.get("recipe") != ARTIFACT_SIZE_CONTRACT_RECIPE
                    or transform.get("order_only_inputs")
                    != ["test_iso/hello.iso"]
                    or not isinstance(inputs, list)
                    or not all(isinstance(path, str) for path in inputs)
                    or len(inputs)
                    != len(ARTIFACT_SIZE_CONTRACT_TRANSFORM_INPUTS)
                    or set(inputs) != ARTIFACT_SIZE_CONTRACT_TRANSFORM_INPUTS
                ):
                    raise AuditError(
                        "Cupid artifact-size contract transform differs from "
                        "the checked build contract"
                    )
                continue
            if operation == "verify_user_syscall_abi":
                _validate_user_syscall_abi_transform(directory, transform)
                continue
            if directory == "user" and output == "user/native-user-tools":
                _validate_native_user_tools_transform(directory, transform)
                continue
            if (
                directory == "."
                and output in _CUPIDOBJ_INSTALL_SOURCE_DELIVERIES
            ):
                _validate_cupidobj_install_source_delivery(
                    directory,
                    transform,
                    install_source_content[output],
                )
                continue
            if operation in {
                "compile_c_to_elf32_object",
                "compile_c_to_host_object",
            }:
                allowed_compile_tools = (
                    ["host_c_compiler"],
                    ["cupid_c_compiler", "host_python"],
                    ["cupid_builder", "cupid_c_compiler"],
                )
                if tools not in allowed_compile_tools:
                    raise AuditError(
                        f"CupidC active preprocessing compile transform has "
                        f"unexpected tools for {transform.get('output')}: {tools!r}"
                    )
                if tools == ["cupid_c_compiler", "host_python"] and (
                    directory not in {".", "user"}
                    or operation != "compile_c_to_elf32_object"
                ):
                    raise AuditError(
                        "CupidC checked compile transform differs from its "
                        f"freestanding build contract for "
                        f"{transform.get('output')}: "
                        f"directory={directory!r}, operation={operation!r}"
                    )
                profile = _c_preprocessor_profile_for_c_transform(
                    directory, transform
                )
                root = _c_preprocessor_one_c_root(transform)
                logical = _c_preprocessor_logical_path(root)
                entry = source_entries.get(root)
                if entry is None:
                    raise AuditError(
                        f"CupidC active preprocessing root is absent from source "
                        f"inventory: {root}"
                    )
                origin = str(entry.get("origin", ""))
                if logical in _C_PP_DEFERRED_HOSTED_CASES:
                    if (
                        directory != "toolchain"
                        or operation != "compile_c_to_host_object"
                        or profile not in _C_PP_HOSTED_PROFILES
                    ):
                        raise AuditError(
                            f"CupidC active preprocessing hosted deferral "
                            f"transform differs for {logical}: "
                            f"directory={directory!r}, operation={operation!r}, "
                            f"profile={profile!r}"
                        )
                    if origin != "tracked":
                        raise AuditError(
                            f"CupidC active preprocessing hosted deferral is "
                            f"not a tracked source ({origin!r}): {logical}"
                        )
                    deferred_hosted.append(logical)
                    continue
                if origin == "generated":
                    if profile != "KERNEL_I386":
                        raise AuditError(
                            f"CupidC generated root has non-kernel profile: {root}"
                        )
                    generated.append(logical)
                elif origin == "tracked":
                    active_by_profile[profile].append(logical)
                else:
                    raise AuditError(
                        f"CupidC active preprocessing root has unknown origin "
                        f"{origin!r}: {root}"
                    )
                continue
            if operation == "recursive_make":
                if tools != ["make"]:
                    raise AuditError(
                        "CupidC recursive Make transform has unexpected tools "
                        f"for {transform.get('output')}: {tools!r}"
                    )
                # A parent Make rule names child-build sources as prerequisites,
                # but it does not deliver those sources into Cupid OS. The
                # supplemental child graph owns their compile classification.
                continue

            inputs = transform.get("inputs")
            if not isinstance(inputs, list):
                if operation in {
                    "wrap_binary_as_elf32_relocatable",
                    "wrap_text_as_elf32_relocatable",
                }:
                    raise AuditError(
                        f"CupidC delivery transform inputs are absent for "
                        f"{transform.get('output')}"
                    )
                continue
            delivered_inputs = [
                path
                for path in inputs
                if isinstance(path, str)
                and (
                    _language(path) == "cupid_c"
                    or (
                        _language(path) == "c_header"
                        and path.startswith("src/apps/bin/")
                    )
                )
            ]
            if (
                delivered_inputs
                and operation != "wrap_text_as_elf32_relocatable"
            ):
                raise AuditError(
                    f"CupidC active preprocessing found an unclassified Cupid "
                    f"delivery transform: {transform.get('output')} ({operation})"
                )
            if operation != "wrap_text_as_elf32_relocatable":
                continue
            cupid_inputs = [
                path
                for path in inputs
                if isinstance(path, str)
                and _language(path) in {"cupid_c", "c_header"}
            ]
            if not cupid_inputs:
                continue
            if directory != ".":
                raise AuditError(
                    f"CupidC active preprocessing found an unclassified Cupid "
                    f"delivery transform: {transform.get('output')} ({operation})"
                )
            _c_preprocessor_recipe_markers(transform, {"CUPIDOBJ"})
            if tools != ["cupid_object", "cupid_builder"]:
                raise AuditError(
                    f"CupidC delivery transform has unexpected tools for "
                    f"{transform.get('output')}: {tools!r}"
                )
            if len(cupid_inputs) != 1:
                raise AuditError(
                    f"CupidC delivery transform expected exactly one source for "
                    f"{transform.get('output')}; found {len(cupid_inputs)}"
                )
            root = cupid_inputs[0]
            if root.startswith("src/apps/bin/"):
                directory_name, filename = root.removeprefix("src/apps/").rsplit("/", 1)
                suffix = Path(filename).suffix
                identity = f"{directory_name}/$*{suffix}"
                recipe = f"$(CUPIDOBJ) wrap-text $< --identity {identity} -o $@"
                output = root.removesuffix(".cc") + ".o"
                if transform["recipe"] != [recipe] or transform["output"] != output:
                    raise AuditError(f"CupidObj app identity or output changed for {root}")
            logical = _c_preprocessor_logical_path(root)
            if _language(root) == "c_header":
                non_roots.append(logical)
            elif root.startswith("src/apps/bin/browser/"):
                include_only.append(logical)
            elif root.startswith("src/apps/bin/") and root.count("/") == 3:
                active_by_profile["CUPID_RUNTIME"].append(logical)
            else:
                raise AuditError(
                    f"CupidC delivery source has no active-case classification: {root}"
                )

    for profile, expected_count in _C_PP_ACTIVE_COUNTS.items():
        cases = active_by_profile[profile]
        if len(cases) != len(set(cases)):
            raise AuditError(
                f"CupidC active preprocessing profile has duplicate roots: {profile}"
            )
        if len(cases) != expected_count:
            raise AuditError(
                f"CupidC active preprocessing profile {profile} expected "
                f"{expected_count} tracked roots; found {len(cases)}"
            )
    _c_preprocessor_require_exact_paths(
        "generated kernel roots", generated, _C_PP_GENERATED_KERNEL_CASES
    )
    _c_preprocessor_require_exact_paths(
        "delivered non-root headers", non_roots, _C_PP_NON_ROOT_HEADERS
    )
    _c_preprocessor_require_exact_paths(
        "deferred hosted roots", deferred_hosted, _C_PP_DEFERRED_HOSTED_CASES
    )
    if (
        len(include_only) != BROWSER_FRAGMENT_COUNT
        or len(include_only) != len(set(include_only))
    ):
        raise AuditError(
            f"CupidC active preprocessing expected {BROWSER_FRAGMENT_COUNT} "
            f"distinct browser include-only fragments; found {len(include_only)}"
        )
    owners = {
        "src/apps/bin/browser.cc": {path[1:] for path in include_only},
        "src/apps/bin/notepad.cc": {
            "src/apps/bin/ctxt.cc",
            "src/apps/bin/textfile.h",
            *(path[1:] for path in non_roots if path.startswith("/src/apps/bin/notepad_")),
        },
    }
    for owner, required in owners.items():
        includes = source_entries.get(owner, {}).get("includes", [])
        missing = sorted(required.difference(includes))
        if missing:
            raise AuditError(f"CupidC /{owner} lost includes: {missing!r}")

    include_roots, macros, forced_includes = (
        _c_preprocessor_profile_configuration()
    )
    active_rows = tuple(
        (profile.name, path)
        for profile in _C_PP_PROFILE_ROWS
        for path in sorted(active_by_profile[profile.name])
    )
    generated_rows = tuple(("KERNEL_I386", path) for path in sorted(generated))
    return CPreprocessorActiveCasesManifest(
        profiles=_C_PP_PROFILE_ROWS,
        include_roots=include_roots,
        macros=macros,
        forced_includes=forced_includes,
        active_cases=active_rows,
        generated_cases=generated_rows,
        include_only=tuple(
            (path, "/src/apps/bin/browser.cc") for path in sorted(include_only)
        ),
        non_roots=tuple(
            (
                path,
                "delivered header requires a translation-unit owner context",
            )
            for path in sorted(non_roots)
        ),
        deferred_hosted=tuple(
            (path, _c_preprocessor_deferred_reason(path))
            for path in sorted(deferred_hosted)
        ),
    )


def _write_text_atomic(path: Path, payload: str) -> None:
    data = payload.encode("utf-8")
    try:
        if path.read_bytes() == data:
            return
    except FileNotFoundError:
        pass
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb", dir=path.parent, prefix=f".{path.name}.", suffix=".tmp", delete=False
        ) as stream:
            temporary = Path(stream.name)
            stream.write(data)
        temporary.replace(path)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def _check_text(path: Path, expected: str) -> bool:
    try:
        actual = path.read_text(encoding="utf-8")
    except OSError:
        return False
    return actual == expected


def _parse_args(argv: list[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path.cwd())
    parser.add_argument("--make", default="make", help="GNU Make executable")
    parser.add_argument("--target", default="all", help="supported build root")
    parser.add_argument(
        "--supplemental-build",
        action="append",
        default=[],
        metavar="DIRECTORY:TARGET",
        help="additional supported Make root (repeatable)",
    )
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--summary", type=Path, help="generated Markdown summary"
    )
    parser.add_argument(
        "--c-preprocessor-active-cases",
        type=Path,
        help="generated checked X-macro manifest for active CupidC jobs",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify checked outputs and passing contracts without writing",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = _parse_args(argv)
    try:
        supplemental_builds = []
        for specification in args.supplemental_build:
            if ":" not in specification:
                raise AuditError(
                    "supplemental build must use DIRECTORY:TARGET syntax: "
                    f"{specification!r}"
                )
            directory, supplemental_target = specification.rsplit(":", 1)
            if not directory or not supplemental_target:
                raise AuditError(
                    "supplemental build must use DIRECTORY:TARGET syntax: "
                    f"{specification!r}"
                )
            supplemental_builds.append((directory, supplemental_target))
        audit = build_audit(
            args.root,
            args.make,
            args.target,
            supplemental_builds,
        )
        json_payload = report.render_json(audit)
        markdown_payload = report.render_markdown(audit) if args.summary else None
        active_cases_payload = (
            _render_c_preprocessor_active_cases(
                _c_preprocessor_active_cases_manifest(audit)
            )
            if args.c_preprocessor_active_cases
            else None
        )
    except AuditError as exc:
        print(f"build graph audit failed: {exc}", file=sys.stderr)
        return 2

    if args.check:
        stale = []
        if not _check_text(args.output, json_payload):
            stale.append(args.output)
        if args.summary and not _check_text(
            args.summary, markdown_payload or ""
        ):
            stale.append(args.summary)
        if args.c_preprocessor_active_cases and not _check_text(
            args.c_preprocessor_active_cases, active_cases_payload or ""
        ):
            stale.append(args.c_preprocessor_active_cases)
        for path in stale:
            print(
                f"build graph audit out of date: {path.name}", file=sys.stderr
            )
        failed_contracts = [
            name
            for name, contract in audit["contracts"].items()
            if contract.get("status") != "pass"
        ]
        for name in failed_contracts:
            print(
                f"build graph audit contract failed: {name}", file=sys.stderr
            )
        return 1 if stale or failed_contracts else 0

    _write_text_atomic(args.output, json_payload)
    if args.summary and markdown_payload is not None:
        _write_text_atomic(args.summary, markdown_payload)
    if args.c_preprocessor_active_cases and active_cases_payload is not None:
        _write_text_atomic(
            args.c_preprocessor_active_cases, active_cases_payload
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
