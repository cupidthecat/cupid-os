#!/usr/bin/env python3
## @file cupidc_toolchain_contracts.py
#  @brief Build and check SDK contracts with the rebuilt Cupid tools.

"""Build Cupid-owned toolchain contracts across the checked fixed point."""

from __future__ import annotations

import argparse
import errno
import hashlib
import json
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path, PurePosixPath
from typing import Callable, Sequence

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

try:
    from tools.bootstrap_toolchain import (
        BootstrapError,
        CANDIDATE_CUPIDBUILD_LINK,
        CUPIDBUILD_SDK_LINUX_PLAN_SHA256,
        CHECKOUT_SDK_PLAN_SHA256,
        CUPIDBUILD_SDK_SOURCE_NAME,
        EXPECTED_SOURCES,
        EXPECTED_WINDOWS_TARGET,
        WINDOWS_TOOL_IMPORTS,
        PROMOTED_SEED_SCHEMA,
        PROMOTED_WINDOWS_SEED_SCHEMA,
        ToolRunner,
        _validate_i386_relocatable,
        _validate_static_i386_elf,
        _validate_static_i386_pe32,
        _bootstrap_for_manifest_author,
        _candidate_build_plan,
        _checkout_build_plan,
        PREPROCESSOR_MODULES,
        IR_MODULES,
        IR_SDK_PLAN_SHA256,
        EMIT_MODULES,
        FRONTEND_MODULES,
        MACHINE_MODULES,
        COMPILER_SDK_PLAN_SHA256,
        PREPROCESSOR_SDK_PLAN_SHA256,
        _build_plan_sha256,
        _windows_profile_imports,
        capture_source_snapshot,
        freeze_seed_inputs,
        require_live_seed_inputs,
        verify_captured_seed_manifest,
        verify_seed_inputs,
    )
except ModuleNotFoundError:
    from bootstrap_toolchain import (
        BootstrapError,
        CANDIDATE_CUPIDBUILD_LINK,
        CUPIDBUILD_SDK_LINUX_PLAN_SHA256,
        CHECKOUT_SDK_PLAN_SHA256,
        CUPIDBUILD_SDK_SOURCE_NAME,
        EXPECTED_SOURCES,
        EXPECTED_WINDOWS_TARGET,
        WINDOWS_TOOL_IMPORTS,
        PROMOTED_SEED_SCHEMA,
        PROMOTED_WINDOWS_SEED_SCHEMA,
        ToolRunner,
        _validate_i386_relocatable,
        _validate_static_i386_elf,
        _validate_static_i386_pe32,
        _bootstrap_for_manifest_author,
        _candidate_build_plan,
        _checkout_build_plan,
        PREPROCESSOR_MODULES,
        IR_MODULES,
        IR_SDK_PLAN_SHA256,
        EMIT_MODULES,
        FRONTEND_MODULES,
        MACHINE_MODULES,
        COMPILER_SDK_PLAN_SHA256,
        PREPROCESSOR_SDK_PLAN_SHA256,
        _build_plan_sha256,
        _windows_profile_imports,
        capture_source_snapshot,
        freeze_seed_inputs,
        require_live_seed_inputs,
        verify_captured_seed_manifest,
        verify_seed_inputs,
    )

try:
    from tools.user_syscall_abi import (
        UserSyscallAbiError,
        check_syscall_abi,
    )
except ModuleNotFoundError:
    from user_syscall_abi import UserSyscallAbiError, check_syscall_abi


REPORT_SCHEMA = "cupid.toolchain-contracts.v3"
LEGACY_REPORT_SCHEMAS = ("cupid.toolchain-contracts.v2",)
TARGET_ENTRY = 0x08048000
ORDINARY_COMPILE_TIMEOUT = 900
CONVERGED_GENERATIONS = ("stage-three", "stage-four")
TOOL_NAMES = (
    "cupidasm",
    "cupiddis",
    "cupidld",
    "cupidobj",
    "cupidc",
    "cupidbuild",
)
TOOL_PUBLIC_NAMES = {
    name: f"cupidc-{name}.elf" for name in TOOL_NAMES
}
KERNEL_LANG_SOURCES = frozenset(
    {
        "kernel/lang/as_elf.cc",
        "toolchain/tests/cupidasm_kernel_elf_contract.cc",
    }
)
GNU_CONTRACT_SOURCES = frozenset(
    {"toolchain/tests/hosted_i386_runtime_contract.cc"}
)
CONTRACT_QUOTED_INCLUDE_ROOTS = {
    "toolchain/tests/x86_contract.cc": ("/toolchain/tests",),
}
CONTRACT_CONTROL_INPUTS = (
    "tools/__init__.py",
    "tools/bootstrap_stage_release.py",
    "tools/bootstrap_user_abi.py",
    "tools/seed_release_identity.py",
    "toolchain/Makefile",
    "toolchain/contract_parse_internal.cc",
    "toolchain/contract_parse_internal.h",
    "toolchain/tests/toolchain_manifest_contract.cc",
    "tools/bootstrap_toolchain.py",
    "tools/cupidc_toolchain_contracts.py",
    "tools/user_syscall_abi.py",
)

SDK_STAGE_LINK_SOURCE = "toolchain/hosted/sdk_stage_link.cc"
SDK_STAGE_LINK_INPUTS = (
    SDK_STAGE_LINK_SOURCE,
    "toolchain/contract_parse_internal.h",
    "toolchain/cupidbuild.h",
    "toolchain/cupidbuild_host.h",
    *(f"toolchain/hosted/i386-linux/include/{header}" for header in (
        "cupid_host_abi.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h", "string.h",
    )),
)
CONTRACT_BUNDLE_MAX_INPUTS = 512
CONTRACT_BUNDLE_MAX_BYTES = 64 * 1024 * 1024
MANIFEST_AUTHOR_SOURCE = "toolchain/tests/toolchain_manifest_contract.cc"
WINDOWS_MANIFEST_AUTHOR_STARTUP = "toolchain/hosted/i386-windows/tool_start.asm"
WINDOWS_SDK_AUTHOR_RUNNER_STARTUP = (
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
)
MANIFEST_AUTHOR_MAGIC = b"CUPMAN4\0"
MANIFEST_CAPTURED_AUTHOR_MAGIC = b"CUPMAN5\0"
BOOTSTRAP_OBJECT_NAMES = (
    "runtime",
    "ctool",
    "ctool_host",
    "elf32",
    "x86",
    "cupidasm",
    "cupidasm_main",
    "cupiddis",
    "cupiddis_main",
    "cupidobj",
    "cupidobj_main",
    "iso_fixture_bundle",
    "cupidbuild_iso",
    "cupidbuild_iso_capture",
    "cupidbuild_iso_image",
    "cupidbuild_iso_publication",
    "cupidld",
    "cupidld_main",
    "cupidc_pp",
    "cupidc_type",
    "cupidc_frontend",
    "cupidc_ir",
    "cupidc_emit",
    "cupidc_main",
    "cupidbuild",
    "cupidbuild_host",
    "cupidbuild_main",
    "seed_manifest",
    "seed_release",
    "contract_parse_internal",
    "cupidbuild_artifacts",
    "artifact_size_policy",
    "user_syscall_abi",
    "cupidbuild_user_abi",
    "fat16_stage",
    "fat16_names",
    "disk_image",
    "cupidbuild_source_path",
    "cupidbuild_source_file",
    "cupidbuild_source_stage",
    "cupidbuild_disk_integer",
    "cupidbuild_disk_options",
    "cupidbuild_disk_input_discovery",
    "path_encoding",
    "start",
)
WINDOWS_RUNTIME_INPUTS = (
    "toolchain/hosted/i386-linux/include/windows.h",
    "toolchain/hosted/i386-windows/cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/final_path_start.asm",
    "toolchain/hosted/i386-windows/observer_thread.asm",
    "toolchain/hosted/i386-windows/publication_runtime.cc",
    "toolchain/hosted/i386-windows/publication_start.asm",
    "toolchain/hosted/i386-windows/runtime.cc",
    "toolchain/hosted/i386-windows/start.asm",
    "toolchain/hosted/i386-windows/tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_tool_start.asm",
    "toolchain/hosted/i386-windows/utf8_publication_start.asm",
    "toolchain/hosted/i386-windows/utf8_long_path_start.asm",
    "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
    "toolchain/hosted/i386-windows/windows_utf8.cc",
    "toolchain/path_encoding.cc",
    "toolchain/tests/hosted_i386_windows_contract.cc",
    "toolchain/tests/hosted_i386_windows_runtime_contract.cc",
)
USER_SYSCALL_ABI_INPUTS = (
    "kernel/core/types.h",
    "kernel/core/syscall.h",
    "kernel/core/syscall.cc",
    "kernel/fs/vfs.h",
    "kernel/network/socket.h",
    "user/cupid.h",
)
NATIVE_WINDOWS_USER_ABI_BUILD_INPUTS = tuple(
    sorted(
        {
            *USER_SYSCALL_ABI_INPUTS,
            "toolchain/ctool.cc",
            "toolchain/ctool.h",
            "toolchain/ctool_host.cc",
            "toolchain/ctool_host.h",
            "toolchain/hosted/i386-linux/include/cupid_host_abi.h",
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
        }
    )
)
NATIVE_WINDOWS_USER_ABI_COMPILE_PLAN = (
    ("user_syscall_abi", "/toolchain/user_syscall_abi.cc", (), False),
    (
        "contract",
        "/toolchain/tests/user_syscall_abi_contract.cc",
        (),
        False,
    ),
    (
        "ctool_host",
        "/toolchain/ctool_host.cc",
        ("_WIN32=1",),
        False,
    ),
    ("ctool", "/toolchain/ctool.cc", (), False),
    (
        "runtime",
        "/toolchain/hosted/i386-windows/runtime.cc",
        ("_WIN32=1",),
        True,
    ),
)
NATIVE_WINDOWS_USER_ABI_LINK_ORDER = (
    "start",
    "contract",
    "user_syscall_abi",
    "ctool_host",
    "ctool",
    "runtime",
)
# Extra object roles have no executable of their own. Both generations
# compile and compare each object before publishing its owning program.
CONTRACT_MODULES = {
    "cupiddis-images": "toolchain/tests/cupiddis/images_contract.cc",
    "cupiddis-raw": "toolchain/tests/cupiddis/raw_contract.cc",
    "cupidc-object-aggregates": "toolchain/tests/cupidc_object/aggregates.cc",
    "cupidc-object-attributes": "toolchain/tests/cupidc_object/attributes.cc",
    "cupidc-object-automatic": "toolchain/tests/cupidc_object/automatic.cc",
    "cupidc-object-bit-fields": "toolchain/tests/cupidc_object/bit_fields.cc",
    "cupidc-object-bridges": "toolchain/tests/cupidc_object/bridges.cc",
    "cupidc-object-control": "toolchain/tests/cupidc_object/control.cc",
    "cupidc-object-conversions": "toolchain/tests/cupidc_object/conversions.cc",
    "cupidc-object-declarations": "toolchain/tests/cupidc_object/declarations.cc",
    "cupidc-object-descriptors": "toolchain/tests/cupidc_object/descriptors.cc",
    "cupidc-object-entry": "toolchain/tests/cupidc_object/entry.cc",
    "cupidc-object-execution": "toolchain/tests/cupidc_object/execution.cc",
    "cupidc-object-extended": "toolchain/tests/cupidc_object/extended.cc",
    "cupidc-object-file-fabs": "toolchain/tests/cupidc_object/file_fabs.cc",
    "cupidc-object-file-math": "toolchain/tests/cupidc_object/file_math.cc",
    "cupidc-object-floating-math": "toolchain/tests/cupidc_object/floating_math.cc",
    "cupidc-object-hosted": "toolchain/tests/cupidc_object/hosted.cc",
    "cupidc-object-inline-asm": "toolchain/tests/cupidc_object/inline_asm.cc",
    "cupidc-object-integer": "toolchain/tests/cupidc_object/integer.cc",
    "cupidc-object-literals": "toolchain/tests/cupidc_object/literals.cc",
    "cupidc-object-narrow": "toolchain/tests/cupidc_object/narrow.cc",
    "cupidc-object-pointers": "toolchain/tests/cupidc_object/pointers.cc",
    "cupidc-object-ports": "toolchain/tests/cupidc_object/ports.cc",
    "cupidc-object-powers": "toolchain/tests/cupidc_object/powers.cc",
    "cupidc-object-returns": "toolchain/tests/cupidc_object/returns.cc",
    "cupidc-object-scalars": "toolchain/tests/cupidc_object/scalars.cc",
    "cupidc-object-simd": "toolchain/tests/cupidc_object/simd.cc",
    "cupidc-object-static-checks": "toolchain/tests/cupidc_object/static_checks.cc",
    "cupidc-object-static-data": "toolchain/tests/cupidc_object/static_data.cc",
    "cupidc-object-support": "toolchain/tests/cupidc_object/support.cc",
    "cupidc-object-transcendentals": "toolchain/tests/cupidc_object/transcendentals.cc",
    "cupidc-object-transport": "toolchain/tests/cupidc_object/transport.cc",
    "cupidc-object-wide-calls": "toolchain/tests/cupidc_object/wide_calls.cc",
    "cupidc-object-wide-ops": "toolchain/tests/cupidc_object/wide_ops.cc",
    "cupidc-object-wide-values": "toolchain/tests/cupidc_object/wide_values.cc",
}
CONTRACT_MODULE_HEADERS = (
    "toolchain/tests/cupiddis/contract.h",
    "toolchain/tests/cupidc_object/contract.h",
    "toolchain/tests/cupidc_object/floating.h",
    "toolchain/tests/cupidc_object/machine.h",
    "toolchain/tests/cupidc_object/modes.h",
    "toolchain/tests/cupidc_object/symbolic.h",
    "toolchain/tests/cupidc_object/validation.h",
)
CONTRACT_LINK_OBJECT_KEYS = frozenset(
    {
        name
        for name, _source, _gnu_extensions in EXPECTED_SOURCES
        if not name.endswith("_main")
    }
    | {"as_elf", "contract", "start", "user_syscall_abi", *CONTRACT_MODULES}
)


class ContractError(RuntimeError):
    """A checked contract build or publication failed."""


def _announce(message: str) -> None:
    print(f"CupidC toolchain contracts: {message}", flush=True)


@dataclass(frozen=True)
class ContractPlan:
    name: str
    source: str
    link_objects: tuple[str, ...]
    compile_timeout: int = ORDINARY_COMPILE_TIMEOUT
    exclusive_compile: bool = False

    @property
    def artifact(self) -> str:
        return f"{self.name}-contract.elf"


CONTRACT_PLANS = (
    ContractPlan(
        "core",
        "toolchain/tests/core_contract.cc",
        ("start", "contract", "ctool_host", "ctool", "runtime"),
    ),
    ContractPlan(
        "user-syscall-abi",
        "toolchain/tests/user_syscall_abi_contract.cc",
        ("start", "contract", "user_syscall_abi", "ctool_host", "ctool", "runtime"),
    ),
    ContractPlan(
        "cupidc-pp",
        "toolchain/tests/cupidc_pp_contract.cc",
        ("start", "contract", "cupidc_pp", "cupidc_pp_lex", "cupidc_pp_expand",
         "cupidc_pp_condition", "cupidc_pp_directives", "ctool_host", "ctool", "runtime"),
    ),
    ContractPlan(
        "cupidc-type",
        "toolchain/tests/cupidc_type_contract.cc",
        (
            "start",
            "contract",
            "cupidc_type",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidc-frontend",
        "toolchain/tests/cupidc_frontend_contract.cc",
        (
            "start",
            "contract",
            "cupidc_frontend",
            "cupidc_frontend_addresses",
            "cupidc_frontend_assembly_operands",
            "cupidc_frontend_assembly_validation",
            "cupidc_frontend_attributes",
            "cupidc_frontend_bindings",
            "cupidc_frontend_composite",
            "cupidc_frontend_constant_expression",
            "cupidc_frontend_conversions",
            "cupidc_frontend_declarations",
            "cupidc_frontend_declarators",
            "cupidc_frontend_definitions",
            "cupidc_frontend_floating_constants",
            "cupidc_frontend_initializers",
            "cupidc_frontend_layout_queries",
            "cupidc_frontend_literals",
            "cupidc_frontend_operators",
            "cupidc_frontend_postfix",
            "cupidc_frontend_publish",
            "cupidc_frontend_statements",
            "cupidc_frontend_static_values",
            "cupidc_frontend_syntax_nodes",
            "cupidc_frontend_types",
            "cupidc_type",
            "cupidc_pp",
            "cupidc_pp_lex",
            "cupidc_pp_expand",
            "cupidc_pp_condition",
            "cupidc_pp_directives",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidc-ir",
        "toolchain/tests/cupidc_ir_contract.cc",
        (
            "start",
            "contract",
            "cupidc_ir",
            "cupidc_ir_assembly",
            "cupidc_ir_types",
            "cupidc_ir_stack",
            "cupidc_ir_expressions",
            "cupidc_ir_arithmetic",
            "cupidc_ir_stores",
            "cupidc_ir_initializers",
            "cupidc_ir_control",
            "cupidc_ir_functions",
            "cupidc_frontend",
            "cupidc_frontend_addresses",
            "cupidc_frontend_assembly_operands",
            "cupidc_frontend_assembly_validation",
            "cupidc_frontend_attributes",
            "cupidc_frontend_bindings",
            "cupidc_frontend_composite",
            "cupidc_frontend_constant_expression",
            "cupidc_frontend_conversions",
            "cupidc_frontend_declarations",
            "cupidc_frontend_declarators",
            "cupidc_frontend_definitions",
            "cupidc_frontend_floating_constants",
            "cupidc_frontend_initializers",
            "cupidc_frontend_layout_queries",
            "cupidc_frontend_literals",
            "cupidc_frontend_operators",
            "cupidc_frontend_postfix",
            "cupidc_frontend_publish",
            "cupidc_frontend_statements",
            "cupidc_frontend_static_values",
            "cupidc_frontend_syntax_nodes",
            "cupidc_frontend_types",
            "cupidc_type",
            "cupidc_pp",
            "cupidc_pp_lex",
            "cupidc_pp_expand",
            "cupidc_pp_condition",
            "cupidc_pp_directives",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidc-object",
        "toolchain/tests/cupidc_object_contract.cc",
        (
            "start",
            "contract",
            "cupidc-object-aggregates",
            "cupidc-object-attributes",
            "cupidc-object-automatic",
            "cupidc-object-bit-fields",
            "cupidc-object-bridges",
            "cupidc-object-control",
            "cupidc-object-conversions",
            "cupidc-object-declarations",
            "cupidc-object-descriptors",
            "cupidc-object-entry",
            "cupidc-object-execution",
            "cupidc-object-extended",
            "cupidc-object-file-fabs",
            "cupidc-object-file-math",
            "cupidc-object-floating-math",
            "cupidc-object-hosted",
            "cupidc-object-inline-asm",
            "cupidc-object-integer",
            "cupidc-object-literals",
            "cupidc-object-narrow",
            "cupidc-object-pointers",
            "cupidc-object-ports",
            "cupidc-object-powers",
            "cupidc-object-returns",
            "cupidc-object-scalars",
            "cupidc-object-simd",
            "cupidc-object-static-checks",
            "cupidc-object-static-data",
            "cupidc-object-support",
            "cupidc-object-transcendentals",
            "cupidc-object-transport",
            "cupidc-object-wide-calls",
            "cupidc-object-wide-ops",
            "cupidc-object-wide-values",
            "cupidc_emit",
            "cupidc_emit_asm",
            "cupidc_emit_asm_registers",
            "cupidc_emit_asm_x87",
            "cupidc_emit_calls",
            "cupidc_emit_data",
            "cupidc_emit_file_assembly",
            "cupidc_emit_float",
            "cupidc_emit_functions",
            "cupidc_emit_instructions",
            "cupidc_emit_types",
            "cupidc_emit_wide",
            "cupidc_emit_x86",
            "cupidc_ir",
            "cupidc_ir_assembly",
            "cupidc_ir_types",
            "cupidc_ir_stack",
            "cupidc_ir_expressions",
            "cupidc_ir_arithmetic",
            "cupidc_ir_stores",
            "cupidc_ir_initializers",
            "cupidc_ir_control",
            "cupidc_ir_functions",
            "cupidc_frontend",
            "cupidc_frontend_addresses",
            "cupidc_frontend_assembly_operands",
            "cupidc_frontend_assembly_validation",
            "cupidc_frontend_attributes",
            "cupidc_frontend_bindings",
            "cupidc_frontend_composite",
            "cupidc_frontend_constant_expression",
            "cupidc_frontend_conversions",
            "cupidc_frontend_declarations",
            "cupidc_frontend_declarators",
            "cupidc_frontend_definitions",
            "cupidc_frontend_floating_constants",
            "cupidc_frontend_initializers",
            "cupidc_frontend_layout_queries",
            "cupidc_frontend_literals",
            "cupidc_frontend_operators",
            "cupidc_frontend_postfix",
            "cupidc_frontend_publish",
            "cupidc_frontend_statements",
            "cupidc_frontend_static_values",
            "cupidc_frontend_syntax_nodes",
            "cupidc_frontend_types",
            "cupidc_type",
            "cupidc_pp",
            "cupidc_pp_lex",
            "cupidc_pp_expand",
            "cupidc_pp_condition",
            "cupidc_pp_directives",
            "cupidasm", "cupidasm_elf", "cupidasm_expr", "cupidasm_layout", "cupidasm_lex", "cupidasm_parse", "cupidasm_raw",
            "cupidld",
            "x86", "x86_decode", "x86_encode",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
        compile_timeout=1800,
        exclusive_compile=True,
    ),
    ContractPlan(
        "elf32",
        "toolchain/tests/elf32_contract.cc",
        ("start", "contract", "elf32", "ctool_host", "ctool", "runtime"),
    ),
    ContractPlan(
        "x86",
        "toolchain/tests/x86_contract.cc",
        ("start", "contract", "x86", "x86_decode", "x86_encode", "ctool_host", "ctool", "runtime"),
    ),
    ContractPlan(
        "cupiddis",
        "toolchain/tests/cupiddis_contract.cc",
        (
            "start",
            "contract",
            "cupiddis-images",
            "cupiddis-raw",
            "cupiddis", "cupiddis_order", "cupiddis_policy", "cupiddis_raw", "cupiddis_render_code", "cupiddis_render_metadata",
            "x86", "x86_decode", "x86_encode",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidasm",
        "toolchain/tests/cupidasm_contract.cc",
        (
            "start",
            "contract",
            "cupidasm", "cupidasm_elf", "cupidasm_expr", "cupidasm_layout", "cupidasm_lex", "cupidasm_parse", "cupidasm_raw",
            "x86", "x86_decode", "x86_encode",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidasm-demos",
        "toolchain/tests/cupidasm_demos_contract.cc",
        (
            "start",
            "contract",
            "cupidasm", "cupidasm_elf", "cupidasm_expr", "cupidasm_layout", "cupidasm_lex", "cupidasm_parse", "cupidasm_raw",
            "x86", "x86_decode", "x86_encode",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidasm-kernel-elf",
        "toolchain/tests/cupidasm_kernel_elf_contract.cc",
        (
            "start",
            "contract",
            "as_elf",
            "cupidld",
            "cupidasm", "cupidasm_elf", "cupidasm_expr", "cupidasm_layout", "cupidasm_lex", "cupidasm_parse", "cupidasm_raw",
            "x86", "x86_decode", "x86_encode",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidobj",
        "toolchain/tests/cupidobj_contract.cc",
        (
            "start",
            "contract",
            "cupidobj",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
    ContractPlan(
        "cupidld",
        "toolchain/tests/cupidld_contract.cc",
        (
            "start",
            "contract",
            "cupidld",
            "elf32",
            "ctool_host",
            "ctool",
            "runtime",
        ),
    ),
)


def validate_plans(plans: Sequence[ContractPlan]) -> None:
    names: set[str] = set()
    sources: set[str] = set()
    exclusive_count = 0
    for plan in plans:
        if not plan.source.endswith(".cc"):
            raise ContractError(
                "Cupid-owned contract source must end in .cc: "
                f"{plan.source}"
            )
        if not plan.source.startswith("toolchain/tests/"):
            raise ContractError(
                f"contract source leaves toolchain/tests: {plan.source}"
            )
        if plan.name in names or plan.source in sources:
            raise ContractError(f"contract plan is duplicated: {plan.name}")
        if type(plan.compile_timeout) is not int or plan.compile_timeout < 1:
            raise ContractError(
                f"contract compile timeout is invalid: {plan.name}"
            )
        if type(plan.exclusive_compile) is not bool:
            raise ContractError(
                f"contract compile admission is invalid: {plan.name}"
            )
        has_extended_timeout = (
            plan.compile_timeout > ORDINARY_COMPILE_TIMEOUT
        )
        if plan.exclusive_compile != has_extended_timeout:
            raise ContractError(
                "extended contract compile budget must be exclusive: "
                f"{plan.name}"
            )
        unknown_objects = sorted(
            set(plan.link_objects) - CONTRACT_LINK_OBJECT_KEYS
        )
        if unknown_objects:
            raise ContractError(
                f"contract link object is unknown: {plan.name}: "
                f"{', '.join(unknown_objects)}"
            )
        if (
            len(plan.link_objects) < 4
            or plan.link_objects[0] != "start"
            or plan.link_objects[1] != "contract"
            or plan.link_objects[-1] != "runtime"
            or len(set(plan.link_objects)) != len(plan.link_objects)
        ):
            raise ContractError(
                f"contract link order is invalid: {plan.name}"
            )
        names.add(plan.name)
        sources.add(plan.source)
        exclusive_count += int(plan.exclusive_compile)
    if exclusive_count != 1:
        raise ContractError("contract compile admission policy differs")


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def _contract_input_paths(
    root: Path, *, include_sdk_link_worker: bool = False,
) -> tuple[Path, ...]:
    paths = {
        root / plan.source for plan in CONTRACT_PLANS
    }
    paths.update(root / path for path in CONTRACT_MODULES.values())
    paths.update(root / path for path in CONTRACT_MODULE_HEADERS)
    paths.update(root / path for path in CONTRACT_CONTROL_INPUTS)
    if include_sdk_link_worker:
        paths.add(root / SDK_STAGE_LINK_SOURCE)
    paths.update(root / path for path in WINDOWS_RUNTIME_INPUTS)
    paths.update(root / path for path in USER_SYSCALL_ABI_INPUTS)
    paths.add(root / "toolchain/tests/hosted_i386_runtime_contract.cc")
    paths.add(root / "kernel/lang/as_elf.cc")
    paths.add(root / "kernel/lang/as_elf.h")
    paths.add(root / "toolchain/x86.cc")
    paths.update((root / "toolchain").glob("*.h"))
    paths.update((root / "toolchain/tests").glob("*.inc"))
    paths.update((root / "toolchain/tests").glob("*.h"))
    paths.update((root / "toolchain/tests/cupiddis").glob("*.inc"))
    paths.update((root / "toolchain/tests/cupiddis").glob("*.h"))
    paths.update((root / "toolchain/tests/cupidc_object").glob("*.inc"))
    paths.update((root / "toolchain/tests/cupidc_object").glob("*.h"))
    paths.update(
        (root / "toolchain/hosted/i386-linux/include").glob("*.h")
    )
    missing = sorted(
        path.relative_to(root).as_posix()
        for path in paths
        if not path.is_file() or path.is_symlink()
    )
    if missing:
        raise ContractError(
            "contract input is missing or is a symlink: "
            + ", ".join(missing)
        )
    return tuple(
        sorted(paths, key=lambda path: path.relative_to(root).as_posix())
    )


def _snapshot_inputs(root: Path, paths: Sequence[Path]) -> dict[str, str]:
    return {
        path.relative_to(root).as_posix(): _sha256(path)
        for path in paths
    }


def _snapshot_contract_inputs(
    root: Path, paths: Sequence[Path]
) -> dict[str, dict[str, object]]:
    snapshot: dict[str, dict[str, object]] = {}
    for path in paths:
        payload = path.read_bytes()
        snapshot[path.relative_to(root).as_posix()] = {
            "sha256": hashlib.sha256(payload).hexdigest(),
            "size": len(payload),
        }
    return snapshot


def _native_windows_user_abi_input_paths(root: Path) -> tuple[Path, ...]:
    root = root.resolve()
    paths: list[Path] = []
    for logical_path in NATIVE_WINDOWS_USER_ABI_BUILD_INPUTS:
        path = root.joinpath(*PurePosixPath(logical_path).parts)
        try:
            resolved = path.resolve(strict=True)
            resolved.relative_to(root)
        except (OSError, ValueError) as error:
            raise ContractError(
                "native Windows user ABI input is unavailable: "
                f"{logical_path}"
            ) from error
        if path.is_symlink() or not resolved.is_file():
            raise ContractError(
                "native Windows user ABI input is not a regular file: "
                f"{logical_path}"
            )
        paths.append(path)
    return tuple(paths)


def _require_native_windows_user_abi_inputs_unchanged(
    root: Path, expected: dict[str, str]
) -> None:
    actual = _snapshot_inputs(
        root.resolve(), _native_windows_user_abi_input_paths(root)
    )
    if actual != expected:
        raise ContractError(
            "native Windows user ABI inputs changed while the check ran"
        )


def _freeze_native_windows_user_abi_inputs(
    root: Path, destination: Path
) -> dict[str, str]:
    root = root.resolve()
    paths = _native_windows_user_abi_input_paths(root)
    expected = _snapshot_inputs(root, paths)
    if destination.is_symlink():
        raise ContractError(
            "native Windows user ABI snapshot may not be a symlink"
        )
    if destination.exists():
        if not destination.is_dir() or any(destination.iterdir()):
            raise ContractError(
                "native Windows user ABI snapshot is not empty"
            )
    else:
        destination.mkdir(mode=0o700)
    for source in paths:
        relative = source.relative_to(root)
        target = destination / relative
        target.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
        shutil.copyfile(source, target)
    frozen = _snapshot_inputs(
        destination.resolve(),
        _native_windows_user_abi_input_paths(destination),
    )
    if frozen != expected:
        raise ContractError(
            "native Windows user ABI snapshot differs from its source"
        )
    _require_native_windows_user_abi_inputs_unchanged(root, expected)
    return expected


def _require_inputs_unchanged(
    root: Path, expected: dict[str, dict[str, object]]
) -> None:
    actual = _snapshot_contract_inputs(
        root, _contract_input_paths(root, include_sdk_link_worker=SDK_STAGE_LINK_SOURCE in expected),
    )
    if actual != expected:
        raise ContractError(
            "contract inputs changed while the checked build ran"
        )


def _freeze_contract_inputs(
    root: Path,
    destination: Path,
    paths: Sequence[Path],
    expected: dict[str, dict[str, object]],
    bootstrap_files: dict[str, object] | None = None,
) -> None:
    relative_paths = {
        path.relative_to(root).as_posix()
        for path in paths
    }
    if relative_paths != set(expected):
        raise ContractError(
            "contract input paths differ from the initial snapshot"
        )
    _require_inputs_unchanged(root, expected)
    bootstrap_snapshot: dict[str, dict[str, object]] = {}
    copy_paths = set(paths)
    if bootstrap_files is not None:
        bootstrap_snapshot = _manifest_author_bootstrap_snapshot(
            root, bootstrap_files
        )
        if bootstrap_snapshot != bootstrap_files:
            raise ContractError(
                "bootstrap author inputs differ from the checked bootstrap"
            )
        copy_paths.update(
            root.joinpath(*PurePosixPath(logical_path).parts)
            for logical_path in bootstrap_snapshot
        )
    destination.mkdir()
    for source in sorted(
        copy_paths, key=lambda path: path.relative_to(root).as_posix()
    ):
        relative = source.relative_to(root)
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        if _sha256(source) != _sha256(target):
            raise ContractError(
                f"could not freeze contract input: {relative.as_posix()}"
            )
    frozen = _snapshot_contract_inputs(
        destination, _contract_input_paths(
            destination, include_sdk_link_worker=SDK_STAGE_LINK_SOURCE in expected,
        )
    )
    if frozen != expected:
        raise ContractError(
            "frozen contract inputs differ from the initial snapshot"
        )
    if bootstrap_files is not None:
        frozen_bootstrap = _manifest_author_bootstrap_snapshot(
            destination, bootstrap_files
        )
        live_bootstrap = _manifest_author_bootstrap_snapshot(
            root, bootstrap_files
        )
        if (
            frozen_bootstrap != bootstrap_snapshot
            or live_bootstrap != bootstrap_snapshot
        ):
            raise ContractError(
                "frozen bootstrap author inputs differ from their snapshot"
            )


def _run_clean(
    runner: ToolRunner,
    executable: Path,
    arguments: Sequence[str | Path],
    label: str,
    timeout: int,
    *,
    capture_stdout: bool = False,
) -> str:
    try:
        result = runner.run(executable, arguments, timeout)
    except (BootstrapError, OSError) as error:
        raise ContractError(f"{label} could not run: {error}") from error
    except subprocess.TimeoutExpired as error:
        raise ContractError(
            f"{label} timed out after {timeout} seconds"
        ) from error
    if result.returncode != 0 or (result.stdout and not capture_stdout) or result.stderr:
        detail = result.stderr.strip() or result.stdout.strip()
        suffix = f": {detail}" if detail else ""
        raise ContractError(
            f"{label} failed with status {result.returncode}{suffix}"
        )
    return result.stdout


def _compile_include_arguments(logical_source: str) -> tuple[str, ...]:
    arguments = ["-I", "/toolchain"]
    if logical_source in KERNEL_LANG_SOURCES:
        arguments.extend(("-I", "/kernel/lang"))
    for include_root in CONTRACT_QUOTED_INCLUDE_ROOTS.get(
        logical_source, ()
    ):
        arguments.extend(("-I", include_root))
    arguments.extend(
        (
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
        )
    )
    return tuple(arguments)


def _compile_source(
    runner: ToolRunner,
    compiler: Path,
    source_root: Path,
    logical_source: str,
    output: Path,
    label: str,
    timeout: int,
    *,
    definitions: Sequence[str] = (),
    gnu_extensions: bool | None = None,
    source_bundle: Path | None = None,
) -> None:
    logical_output = "/" + output.relative_to(source_root).as_posix()
    arguments: list[str | Path] = ["--root", source_root]
    if source_bundle is not None:
        arguments.extend(("--source-bundle", source_bundle))
    for definition in definitions:
        arguments.extend(("-D", definition))
    use_gnu_extensions = (
        logical_source in GNU_CONTRACT_SOURCES
        if gnu_extensions is None
        else gnu_extensions
    )
    if use_gnu_extensions:
        arguments.append("--gnu")
    arguments.extend(
        (
            "-c",
            "/" + logical_source,
            *_compile_include_arguments(logical_source),
            "-o",
            logical_output,
        )
    )
    _run_clean(
        runner,
        compiler,
        arguments,
        label,
        timeout,
    )
    _validate_i386_relocatable(output)


def _build_sdk_stage_link_worker(
    source_root: Path, stage: Path, output: Path, checkout: Path,
    snapshot: dict[str, dict[str, object]],
) -> Path:
    output.mkdir(parents=True)
    try:
        inputs = {name: snapshot[name] for name in SDK_STAGE_LINK_INPUTS}
    except KeyError as error:
        raise ContractError(f"SDK worker input is missing: {error.args[0]}") from error
    bundle, _ = _write_contract_bundle(checkout, output / "worker.cupsrc", inputs)
    runner = ToolRunner(source_root)
    object_path = output / "sdk_stage_link.o"
    _compile_source(
        runner, stage / "cupidc.elf", source_root, SDK_STAGE_LINK_SOURCE, object_path,
        "CupidC for the SDK stage worker", ORDINARY_COMPILE_TIMEOUT,
        definitions=("CUPID_SDK_STAGE_I386=1",),
        source_bundle=bundle,
    )
    executable = output / "sdk-stage-link.elf"
    objects = tuple(
        object_path if role == "cupidbuild_main" else stage / f"{role}.o"
        for role in (*CANDIDATE_CUPIDBUILD_LINK, CUPIDBUILD_SDK_SOURCE_NAME)
    )
    _run_clean(
        runner, stage / "cupidld.elf",
        ("-m", "elf_i386", "--text-address", "0x08048000", "--entry", "_start",
         "-o", executable, *objects),
        "CupidLD for the SDK stage worker", 360,
    )
    _validate_static_i386_elf(executable, TARGET_ENTRY)
    return executable


def _write_contract_bundle(
    source_root: Path, output: Path, snapshot: dict[str, dict[str, object]],
) -> tuple[Path, str]:
    if not 0 < len(snapshot) <= CONTRACT_BUNDLE_MAX_INPUTS:
        raise ContractError("SDK contract source bundle input count is out of range")
    payload = bytearray(b"CUPSRC1\n" + struct.pack("<I", len(snapshot)))
    for logical, identity in sorted(snapshot.items()):
        if (not _valid_logical_path(logical) or len(logical) >= 4095 or ":" in logical
                or any(not 32 <= ord(character) < 127 for character in logical)):
            raise ContractError(f"SDK contract source bundle path is invalid: {logical}")
        path = ("/" + logical).encode("ascii")
        source = source_root / logical
        size = identity["size"]
        if len(payload) + 8 + len(path) + size > CONTRACT_BUNDLE_MAX_BYTES:
            raise ContractError("SDK contract source bundle exceeds its byte limit")
        if source.is_symlink():
            raise ContractError(f"SDK contract source bundle input is a symlink: {logical}")
        try:
            with source.open("rb") as captured:
                contents = captured.read(size + 1)
        except OSError as error:
            raise ContractError(f"SDK contract source bundle input is unavailable: {logical}") from error
        if len(contents) != size or hashlib.sha256(contents).hexdigest() != identity["sha256"]:
            raise ContractError(f"SDK contract source bundle input changed: {logical}")
        payload.extend(struct.pack("<II", len(path), size))
        payload.extend(path)
        payload.extend(contents)
    with output.open("xb") as destination:
        destination.write(payload)
    return output, hashlib.sha256(payload).hexdigest()


def _write_sdk_source_bundle_request(workspace: Path, snapshot: dict[str, dict[str, object]]) -> str:
    request = bytearray(b"CUPSRQ1\n" + struct.pack("<I", len(snapshot)))
    for logical, identity in sorted(snapshot.items()):
        path = logical.encode("ascii")
        digest = bytes.fromhex(identity["sha256"])
        request.extend(struct.pack("<I", len(path)))
        request.extend(path)
        request.extend(struct.pack("<II", identity["size"], len(digest)))
        request.extend(digest)
    with (workspace / "sdk-contracts.request").open("xb") as destination:
        destination.write(request)
    return hashlib.sha256(request).hexdigest()


ContractStage = tuple[dict[str, Path], dict[str, Path]]


def _build_native_contract_cohort(
    source_root: Path,
    worker: Path,
    request_digest: str,
    workers: int,
    *,
    checkout: Path | None = None,
) -> tuple[ContractStage, ContractStage, str, tuple[Path, str]]:
    workspace = source_root.parent
    outputs = tuple(source_root / f"contract-{stage}" for stage in CONVERGED_GENERATIONS)
    (workspace / "publication").mkdir()
    for output in outputs:
        output.mkdir()
    ordinary = len(CONTRACT_MODULES) + sum(not plan.exclusive_compile for plan in CONTRACT_PLANS)
    compile_waves = (ordinary + workers - 1) // workers
    link_waves = (len(CONTRACT_PLANS) + workers) // workers
    exclusive = sum(plan.compile_timeout for plan in CONTRACT_PLANS if plan.exclusive_compile)
    # Keep the tool budgets for each generation and the separate runtime check.
    stage_timeout = 2 * 420 + compile_waves * (ORDINARY_COMPILE_TIMEOUT + 60)
    stage_timeout += exclusive + 60 + link_waves * 420
    _announce("CupidBuild started SDK source capture, both contract generations, the runtime check and staging")
    report = _run_clean(
        ToolRunner(source_root), worker,
        ("build-cohort", workspace, request_digest, str(workers), *((checkout,) if checkout else ())),
        "hosted SDK source capture, contract generations and staging through CupidBuild",
        2 * stage_timeout + 120 + 2 * 360,
        capture_stdout=True,
    )
    receipt = report.split("\n")
    if len(receipt) != 3 or receipt[2] or not all(_valid_sha256(digest) for digest in receipt[:2]):
        raise ContractError("CupidBuild returned an invalid SDK cohort receipt")
    bundle_digest, runtime_digest, _ = receipt
    bundle = workspace / "sdk-contracts.cupsrc", bundle_digest
    stages: list[ContractStage] = []
    for output in outputs:
        objects = {plan.name: output / f"{plan.name}-contract.o" for plan in CONTRACT_PLANS}
        objects.update({name: output / f"{name}-contract.o" for name in CONTRACT_MODULES})
        objects.update(as_elf=output / "as_elf.o", runtime=output / "runtime-contract.o")
        executables = {plan.name: output / plan.artifact for plan in CONTRACT_PLANS}
        executables["runtime"] = output / "cupidc-runtime-contract.elf"
        for path in objects.values():
            _validate_i386_relocatable(path)
        for path in executables.values():
            _validate_static_i386_elf(path, TARGET_ENTRY)
        stages.append((objects, executables))
    stage_three, stage_four = stages
    return stage_three, stage_four, runtime_digest, bundle


def _build_contract_stage(
    source_root: Path,
    bootstrap_stage: Path,
    output: Path,
    stage_name: str,
    workers: int,
) -> ContractStage:
    _announce(f"{stage_name} compile started")
    output.mkdir()
    runner = ToolRunner(source_root)

    compiler = bootstrap_stage / "cupidc.elf"
    linker = bootstrap_stage / "cupidld.elf"
    shared = {
        path.stem: path
        for path in bootstrap_stage.glob("*.o")
    }
    if "start" not in shared or "runtime" not in shared:
        raise ContractError(f"{stage_name} bootstrap objects are incomplete")

    as_elf = output / "as_elf.o"
    _compile_source(
        runner, compiler, source_root,
        "kernel/lang/as_elf.cc",
        as_elf,
        f"{stage_name} CupidC for as_elf.cc",
        360,
    )
    shared["as_elf"] = as_elf
    _announce(f"{stage_name} compiled kernel/lang/as_elf.cc")

    def compile_contract(job: tuple[str, str, int]) -> tuple[str, Path]:
        name, source, timeout = job
        contract_object = output / f"{name}-contract.o"
        _compile_source(
            runner, compiler, source_root,
            source,
            contract_object,
            f"{stage_name} CupidC for {source}",
            timeout,
        )
        _announce(f"{stage_name} compiled {source}")
        return name, contract_object

    parallel_plans = [
        (plan.name, plan.source, plan.compile_timeout)
        for plan in CONTRACT_PLANS if not plan.exclusive_compile
    ]
    parallel_plans.extend(
        (name, source, ORDINARY_COMPILE_TIMEOUT) for name, source in CONTRACT_MODULES.items()
    )
    exclusive_plans = tuple(
        plan
        for plan in CONTRACT_PLANS
        if plan.exclusive_compile
    )
    if len(exclusive_plans) != 1:
        raise ContractError(
            f"{stage_name} exclusive contract compile plan differs"
        )
    with ThreadPoolExecutor(max_workers=workers) as executor:
        contract_objects = dict(executor.map(compile_contract, parallel_plans))
    exclusive = exclusive_plans[0]
    exclusive_name, exclusive_object = compile_contract(
        (exclusive.name, exclusive.source, exclusive.compile_timeout)
    )
    shared.update({name: contract_objects[name] for name in CONTRACT_MODULES})
    contract_objects[exclusive_name] = exclusive_object

    runtime_contract = output / "runtime-contract.o"
    _compile_source(
        runner, compiler, source_root,
        "toolchain/tests/hosted_i386_runtime_contract.cc",
        runtime_contract,
        f"{stage_name} CupidC for hosted runtime contract",
        360,
    )
    _announce(f"{stage_name} compiled the hosted runtime contract")

    objects = {
        "as_elf": as_elf,
        **contract_objects,
        "runtime": runtime_contract,
    }
    executables: dict[str, Path] = {}

    def link_contract(plan: ContractPlan) -> tuple[str, Path]:
        executable = output / plan.artifact
        link_legacy_contract(plan, executable)
        _validate_static_i386_elf(executable, TARGET_ENTRY)
        _announce(f"{stage_name} linked {plan.artifact}")
        return plan.name, executable

    def link_legacy_contract(plan: ContractPlan, executable: Path) -> None:
        objects = {
            **shared,
            "contract": contract_objects[plan.name],
        }
        missing = [
            name for name in plan.link_objects if name not in objects
        ]
        if missing:
            raise ContractError(
                f"{plan.name} link object is absent: {', '.join(missing)}"
            )
        _run_clean(
            runner,
            linker,
            (
                "-m",
                "elf_i386",
                "--text-address",
                "0x08048000",
                "--entry",
                "_start",
                "-o",
                executable,
                *[objects[name] for name in plan.link_objects],
            ),
            f"{stage_name} CupidLD for {plan.name}",
            360,
        )
    with ThreadPoolExecutor(max_workers=workers) as executor:
        executables.update(executor.map(link_contract, CONTRACT_PLANS))

    runtime_executable = output / "cupidc-runtime-contract.elf"
    _run_clean(
        runner,
        linker,
        (
            "-m",
            "elf_i386",
            "--text-address",
            "0x08048000",
            "--entry",
            "_start",
            "-o",
            runtime_executable,
            shared["start"],
            runtime_contract,
            shared["runtime"],
        ),
        f"{stage_name} CupidLD for hosted runtime contract",
        360,
    )
    _validate_static_i386_elf(runtime_executable, TARGET_ENTRY)
    _announce(f"{stage_name} linked {runtime_executable.name}")
    executables["runtime"] = runtime_executable
    _announce(f"{stage_name} completed")
    return objects, executables


def _compare_stage_files(
    first: dict[str, Path],
    second: dict[str, Path],
    artifact_kind: str,
) -> dict[str, str]:
    if set(first) != set(second):
        raise ContractError(
            f"{artifact_kind} stage inventories differ"
        )
    comparisons: dict[str, str] = {}
    for name in sorted(first):
        first_bytes = first[name].read_bytes()
        second_bytes = second[name].read_bytes()
        if first_bytes != second_bytes:
            raise ContractError(
                f"{artifact_kind} differs across stages: {name}"
            )
        comparisons[name] = hashlib.sha256(first_bytes).hexdigest()
    return comparisons


def _windows_tool_import_arguments() -> tuple[str, ...]:
    return tuple(
        argument
        for library, procedures in WINDOWS_TOOL_IMPORTS
        for procedure in procedures
        for argument in (
            "--import",
            f"__imp_{procedure}={library}:{procedure}",
        )
    )


def _build_manifest_author(
    source_root: Path,
    stage_four: Path,
    output: Path,
    *,
    stage_worker: Path | None = None,
    source_bundle: tuple[Path, str] | None = None,
    startup_digest: str | None = None,
    workers: int = 2,
    checkout: Path | None = None,
) -> Path:
    output.mkdir()
    runner = ToolRunner(source_root)
    windows = _is_windows_host()
    startup_source = source_root / (
        WINDOWS_MANIFEST_AUTHOR_STARTUP if windows else "toolchain/hosted/i386-linux/start.asm"
    )
    if stage_worker is not None:
        if source_bundle is None:
            raise ContractError("CupidBuild requires the frozen SDK bundle for the manifest author")
        workspace = source_root.parent
        bundle, digest = source_bundle
        timeout = ORDINARY_COMPILE_TIMEOUT + 420
        if windows:
            if not isinstance(startup_digest, str) or not _valid_sha256(startup_digest):
                raise ContractError("CupidBuild requires the captured Windows author startup digest")
            target = ("pe32", startup_digest, str(workers), *((checkout,) if checkout else ()))
            timeout += 120
            if workers == 1:
                timeout += ORDINARY_COMPILE_TIMEOUT
        else:
            target = ("elf32",)
        _run_clean(
            runner, stage_worker,
            ("prepare-author", workspace, bundle.relative_to(workspace).as_posix(), digest, *target),
            "CupidBuild for the SDK manifest author", timeout,
        )
        if windows:
            executable = output / "toolchain-manifest-author.exe"
            _validate_manifest_author_pe(executable)
        else:
            executable = output / "toolchain-manifest-author.elf"
            _validate_static_i386_elf(executable, TARGET_ENTRY)
        return executable

    contract_object = output / "toolchain-manifest-author.o"
    _compile_source(
        runner, stage_four / "cupidc.elf", source_root, MANIFEST_AUTHOR_SOURCE,
        contract_object, "stage four CupidC for the Toolchain manifest author",
        ORDINARY_COMPILE_TIMEOUT,
    )
    parser_object = output / "toolchain-manifest-parser.o"
    _compile_source(
        runner, stage_four / "cupidc.elf", source_root,
        "toolchain/contract_parse_internal.cc", parser_object,
        "stage four CupidC for the shared manifest parser", ORDINARY_COMPILE_TIMEOUT,
    )
    if windows:
        runtime_object = output / "toolchain-manifest-author-runtime.o"
        _compile_source(
            runner,
            stage_four / "cupidc.elf",
            source_root,
            "toolchain/hosted/i386-windows/runtime.cc",
            runtime_object,
            "stage four CupidC for the Windows manifest author runtime",
            ORDINARY_COMPILE_TIMEOUT,
            definitions=("_WIN32=1",),
            gnu_extensions=True,
        )

    startup_object = output / "toolchain-manifest-author-start.o"
    _run_clean(
        runner,
        stage_four / "cupidasm.elf",
        (
            "-f",
            "elf32",
            startup_source,
            "-o",
            startup_object,
        ),
        "stage four CupidASM for the Toolchain manifest author",
        120,
    )
    _validate_i386_relocatable(startup_object)

    if windows:
        executable = output / "toolchain-manifest-author.exe"
        link_arguments: list[str | Path] = [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
        ]
        link_arguments.extend(_windows_tool_import_arguments())
        link_arguments.extend(
            (
                "-o",
                executable,
                startup_object,
                contract_object,
                parser_object,
                runtime_object,
            )
        )
        _run_clean(
            runner,
            stage_four / "cupidld.elf",
            link_arguments,
            "stage four CupidLD for the Windows Toolchain manifest author",
            360,
        )
        _validate_manifest_author_pe(executable)
        return executable

    shared_objects = tuple(
        stage_four / name
        for name in ("ctool_host.o", "ctool.o", "runtime.o")
    )
    for shared_object in shared_objects:
        _validate_i386_relocatable(shared_object)
    executable = output / "toolchain-manifest-author.elf"
    _run_clean(
        runner,
        stage_four / "cupidld.elf",
        (
            "-m",
            "elf_i386",
            "--text-address",
            "0x08048000",
            "--entry",
            "_start",
            "-o",
            executable,
            startup_object,
            contract_object,
            parser_object,
            *shared_objects,
        ),
        "stage four CupidLD for the Toolchain manifest author",
        360,
    )
    _validate_static_i386_elf(executable, TARGET_ENTRY)
    return executable


def _validate_manifest_author_pe(executable: Path) -> None:
    try:
        _validate_static_i386_pe32(executable, int(EXPECTED_WINDOWS_TARGET["entry"]), WINDOWS_TOOL_IMPORTS)
    except (BootstrapError, OSError) as error:
        raise ContractError("stage four CupidLD produced an invalid Windows Toolchain manifest author") from error


def _build_windows_sdk_author_runner(
    workspace: Path,
    stage_worker: Path,
    source_bundle: tuple[Path, str],
    inputs: dict[str, object],
    workers: int,
    *,
    checkout: Path | None = None,
) -> Path:
    startup_digests = []
    for logical in WINDOWS_SDK_AUTHOR_RUNNER_STARTUP:
        record = inputs.get(logical)
        digest = record.get("sha256") if isinstance(record, dict) else None
        if not isinstance(digest, str) or not _valid_sha256(digest):
            raise ContractError(f"CupidBuild requires the captured startup digest for {logical}")
        startup_digests.append(digest)
    bundle, digest = source_bundle
    waves = (7 + workers - 1) // workers
    _run_clean(
        ToolRunner(workspace), stage_worker,
        ("prepare-author-runner", workspace, bundle.relative_to(workspace).as_posix(),
         digest, *startup_digests, str(workers), *((checkout,) if checkout else ())),
        "CupidBuild for the Windows SDK author runner", waves * ORDINARY_COMPILE_TIMEOUT + 660,
    )
    runner = workspace / "source" / "manifest-author-build" / "sdk-author-runner.exe"
    imports = _windows_profile_imports(
        "cupidbuild", utf8=True, long_paths=True, user_link_aliases=True, observer_workers=True,
    )
    try:
        _validate_static_i386_pe32(runner, int(EXPECTED_WINDOWS_TARGET["entry"]), imports)
    except (BootstrapError, OSError) as error:
        raise ContractError("stage four CupidLD produced an invalid Windows SDK author runner") from error
    return runner


def _run_runtime_contract(
    root: Path, executable: Path, workspace: Path
) -> None:
    runner = ToolRunner(root)
    output = workspace / "runtime-contract.txt"
    missing = workspace / "missing.txt"
    result = runner.run(executable, (output, missing), 60)
    if (
        result.returncode != 0
        or result.stdout !=
        "printf-ok 7\nputs-ok\nfputs-ok\nruntime-ok\n"
        or result.stderr
        or output.read_text(encoding="ascii") != "ok -12 0000002A\n"
        or missing.exists()
    ):
        raise ContractError(
            "hosted runtime contract failed after checked linking"
        )


def _artifact_record(path: Path) -> dict[str, object]:
    return {
        "path": path.name,
        "sha256": _sha256(path),
        "size": path.stat().st_size,
    }


def _append_author_bytes(payload: bytearray, value: bytes | bytearray) -> None:
    if len(value) > 0xFFFFFFFF:
        raise ContractError("manifest author fact exceeds its framing limit")
    payload.extend(struct.pack("<I", len(value)))
    payload.extend(value)


def _append_author_observations(
    payload: bytearray,
    observations: Sequence[tuple[str, int, int, str]],
) -> None:
    if len(observations) > 0xFFFFFFFF:
        raise ContractError(
            "manifest author observation inventory exceeds its framing limit"
        )
    payload.extend(struct.pack("<I", len(observations)))
    for name, kind, size, digest in observations:
        if (
            isinstance(kind, bool)
            or not isinstance(kind, int)
            or kind < 0
            or kind > 0xFFFFFFFF
            or isinstance(size, bool)
            or not isinstance(size, int)
            or size < 0
            or size > 0xFFFFFFFFFFFFFFFF
            or not _valid_sha256(digest)
        ):
            raise ContractError("manifest author observation differs")
        try:
            encoded_name = name.encode("ascii")
            encoded_digest = digest.encode("ascii")
        except (AttributeError, UnicodeEncodeError) as error:
            raise ContractError(
                "manifest author observation is not ASCII"
            ) from error
        _append_author_bytes(payload, encoded_name)
        payload.extend(struct.pack("<IQ", kind, size))
        _append_author_bytes(payload, encoded_digest)


def _append_author_pairs(
    payload: bytearray,
    pairs: Sequence[tuple[str, int, bytes, int, bytes]],
) -> None:
    if len(pairs) > 0xFFFFFFFF:
        raise ContractError(
            "manifest author pair inventory exceeds its framing limit"
        )
    payload.extend(struct.pack("<I", len(pairs)))
    for name, first_kind, first_bytes, second_kind, second_bytes in pairs:
        if (
            isinstance(first_kind, bool)
            or not isinstance(first_kind, int)
            or first_kind < 0
            or first_kind > 0xFFFFFFFF
            or isinstance(second_kind, bool)
            or not isinstance(second_kind, int)
            or second_kind < 0
            or second_kind > 0xFFFFFFFF
            or not isinstance(first_bytes, bytes)
            or not isinstance(second_bytes, bytes)
        ):
            raise ContractError("manifest author pair evidence differs")
        try:
            encoded_name = name.encode("ascii")
        except (AttributeError, UnicodeEncodeError) as error:
            raise ContractError(
                "manifest author pair name is not ASCII"
            ) from error
        _append_author_bytes(payload, encoded_name)
        payload.extend(struct.pack("<I", first_kind))
        _append_author_bytes(payload, first_bytes)
        payload.extend(struct.pack("<I", second_kind))
        _append_author_bytes(payload, second_bytes)


def _manifest_seed_context(seed) -> bytes:
    """Capture policy facts after the shared reader validates one pinned cohort.

    The caller retains the original observation lifetime through publication.
    The returned bytes carry identities, not release authority.
    """
    try:
        require_live_seed_inputs(seed)
        checked = verify_seed_inputs(seed.live_manifest_path)
        if (checked.manifest_bytes != seed.manifest_bytes or
                checked.artifact_bytes != seed.artifact_bytes or
                checked.manifest.get("schema") != PROMOTED_SEED_SCHEMA):
            raise ContractError("captured manifest seed differs from the checked cohort")
        require_live_seed_inputs(seed, checked)
    except (BootstrapError, OSError) as error:
        raise ContractError(f"cannot capture manifest seed context: {error}") from error
    return _encode_manifest_seed_context(checked.manifest, checked.manifest_sha256)


def _encode_manifest_seed_context(document: dict[str, object], digest: str) -> bytes:
    payload = bytearray()
    _append_author_bytes(payload, digest.encode("ascii"))
    _append_author_bytes(payload, document["build_plan_sha256"].encode("ascii"))
    rows = sorted(document["artifacts"], key=lambda row: row["file"])
    payload.extend(struct.pack("<I", len(rows)))
    for row in rows:
        _append_author_bytes(payload, row["file"].encode("ascii"))
        payload.extend(struct.pack("<Q", row["size"]))
        _append_author_bytes(payload, row["sha256"].encode("ascii"))
    return bytes(payload)


def _manifest_seed_context_from_captured(
    manifest_bytes: bytes, artifacts: Sequence[tuple[str, bytes]]
) -> bytes:
    """Validate the retained seed payloads before framing their identities."""
    names = [name for name, _payload in artifacts]
    expected = {role + ".elf" for role in TOOL_NAMES}
    if len(names) != len(expected) or set(names) != expected:
        raise ContractError("captured manifest seed tool inventory differs")
    try:
        document = verify_captured_seed_manifest(manifest_bytes, dict(artifacts))
    except BootstrapError as error:
        raise ContractError(f"cannot validate captured manifest seed: {error}") from error
    if document["schema"] != PROMOTED_SEED_SCHEMA:
        raise ContractError("captured manifest seed differs from the checked cohort")
    return _encode_manifest_seed_context(document, hashlib.sha256(manifest_bytes).hexdigest())


def _manifest_author_prefix(
    artifact_observations: Sequence[tuple[str, int, int, str]],
    input_observations: Sequence[tuple[str, int, int, str]],
    bootstrap_observations: Sequence[tuple[str, int, int, str]],
    bootstrap_snapshot_sha256: str,
    seed_path: str,
    seed_manifest: bytes,
    seed_observations: Sequence[tuple[str, int, int, str]],
    *, seed_context: bytes | None = None,
) -> bytearray:
    payload = bytearray(MANIFEST_AUTHOR_MAGIC if seed_context is None else MANIFEST_CAPTURED_AUTHOR_MAGIC)
    if seed_context is not None:
        if not isinstance(seed_context, bytes) or not seed_context:
            raise ContractError("manifest author captured seed context is unavailable")
        payload.extend(seed_context)
    _append_author_observations(payload, artifact_observations)
    _append_author_observations(payload, input_observations)
    _append_author_observations(payload, bootstrap_observations)
    _append_author_tail(payload, bootstrap_snapshot_sha256, seed_path, seed_manifest, seed_observations)
    return payload


def _append_author_tail(
    payload: bytearray,
    bootstrap_snapshot_sha256: str,
    seed_path: str,
    seed_manifest: bytes,
    seed_observations: Sequence[tuple[str, int, int, str]],
) -> None:
    _append_author_seed_reference(payload, bootstrap_snapshot_sha256, seed_path)
    _append_author_bytes(payload, seed_manifest)
    _append_author_observations(payload, seed_observations)


def _append_author_seed_reference(
    payload: bytearray, bootstrap_snapshot_sha256: str, seed_path: str,
) -> None:
    if not _valid_sha256(bootstrap_snapshot_sha256):
        raise ContractError("manifest author bootstrap snapshot differs")
    _append_author_bytes(payload, bootstrap_snapshot_sha256.encode("ascii"))
    try:
        encoded_seed_path = seed_path.encode("ascii")
    except (AttributeError, UnicodeEncodeError) as error:
        raise ContractError("manifest author seed path is not ASCII") from error
    _append_author_bytes(payload, encoded_seed_path)


def _manifest_author_request(
    artifact_observations: Sequence[tuple[str, int, int, str]],
    input_observations: Sequence[tuple[str, int, int, str]],
    bootstrap_observations: Sequence[tuple[str, int, int, str]],
    bootstrap_snapshot_sha256: str,
    seed_path: str,
    seed_manifest: bytes,
    seed_observations: Sequence[tuple[str, int, int, str]],
    object_pairs: Sequence[tuple[str, int, bytes, int, bytes]],
    executable_pairs: Sequence[tuple[str, int, bytes, int, bytes]],
    bootstrap_object_pairs: Sequence[tuple[str, int, bytes, int, bytes]],
    bootstrap_tool_pairs: Sequence[tuple[str, int, bytes, int, bytes]],
    *, seed_context: bytes | None = None,
) -> bytes:
    payload = _manifest_author_prefix(
        artifact_observations, input_observations, bootstrap_observations,
        bootstrap_snapshot_sha256, seed_path, seed_manifest, seed_observations,
        seed_context=seed_context,
    )
    _append_author_pairs(payload, object_pairs)
    _append_author_pairs(payload, executable_pairs)
    _append_author_pairs(payload, bootstrap_object_pairs)
    _append_author_pairs(payload, bootstrap_tool_pairs)
    return bytes(payload)


def _manifest_author_bootstrap_snapshot(
    source_root: Path, files: dict[str, object]
) -> dict[str, dict[str, object]]:
    snapshot: dict[str, dict[str, object]] = {}
    source_root = source_root.resolve()
    for logical_path in sorted(files):
        if not _valid_logical_path(logical_path):
            raise ContractError(
                "manifest author bootstrap input path differs"
            )
        source = source_root.joinpath(*PurePosixPath(logical_path).parts)
        if source.is_symlink():
            raise ContractError(
                "manifest author bootstrap input is a symlink: "
                f"{logical_path}"
            )
        try:
            resolved = source.resolve(strict=True)
            resolved.relative_to(source_root)
            contents = resolved.read_bytes()
        except (OSError, ValueError) as error:
            raise ContractError(
                "manifest author bootstrap input is unavailable: "
                f"{logical_path}"
            ) from error
        if not resolved.is_file():
            raise ContractError(
                "manifest author bootstrap input is not a regular file: "
                f"{logical_path}"
            )
        snapshot[logical_path] = {
            "sha256": hashlib.sha256(contents).hexdigest(),
            "size": len(contents),
        }
    return snapshot


def _capture_stage_pairs(
    first: dict[str, Path],
    second: dict[str, Path],
    artifact_kind: str,
) -> tuple[tuple[str, int, bytes, int, bytes], ...]:
    if set(first) != set(second):
        raise ContractError(
            f"{artifact_kind} stage inventories differ"
        )
    return tuple(
        (
            name,
            *_capture_regular_stage_file(
                first[name], artifact_kind, name
            ),
            *_capture_regular_stage_file(
                second[name], artifact_kind, name
            ),
        )
        for name in sorted(first)
    )


def _capture_regular_stage_file(
    path: Path, artifact_kind: str, name: str
) -> tuple[int, bytes]:
    try:
        path_status = path.lstat()
    except OSError as error:
        raise ContractError(
            f"{artifact_kind} stage file is unavailable: {name}: {error}"
        ) from error
    if not stat.S_ISREG(path_status.st_mode):
        raise ContractError(
            f"{artifact_kind} stage file is not a regular file: {name}"
        )

    flags = os.O_RDONLY
    flags |= getattr(os, "O_BINARY", 0)
    flags |= getattr(os, "O_CLOEXEC", 0)
    flags |= getattr(os, "O_NOFOLLOW", 0)
    descriptor = -1
    try:
        descriptor = os.open(path, flags)
        opened_status = os.fstat(descriptor)
        if (
            not stat.S_ISREG(opened_status.st_mode)
            or _stage_file_identity(opened_status)
            != _stage_file_identity(path_status)
        ):
            raise ContractError(
                f"{artifact_kind} stage file identity changed: {name}"
            )
        payload = bytearray()
        while True:
            block = os.read(descriptor, 1024 * 1024)
            if not block:
                break
            payload.extend(block)
        final_status = os.fstat(descriptor)
    except ContractError:
        raise
    except OSError as error:
        raise ContractError(
            f"{artifact_kind} stage file could not be captured: "
            f"{name}: {error}"
        ) from error
    finally:
        if descriptor >= 0:
            os.close(descriptor)

    try:
        live_status = path.lstat()
    except OSError as error:
        raise ContractError(
            f"{artifact_kind} stage file changed during capture: "
            f"{name}: {error}"
        ) from error
    if (
        not stat.S_ISREG(live_status.st_mode)
        or _stage_file_identity(opened_status)
        != _stage_file_identity(final_status)
        or _stage_file_identity(path_status)
        != _stage_file_identity(live_status)
    ):
        raise ContractError(
            f"{artifact_kind} stage file changed during capture: {name}"
        )
    return 1, bytes(payload)


def _stage_file_identity(value: os.stat_result) -> tuple[int, ...]:
    return (
        value.st_dev,
        value.st_ino,
        stat.S_IFMT(value.st_mode),
        value.st_size,
        value.st_mtime_ns,
    )


SDK_PRODUCER_PLANS = (CUPIDBUILD_SDK_LINUX_PLAN_SHA256, PREPROCESSOR_SDK_PLAN_SHA256, IR_SDK_PLAN_SHA256, COMPILER_SDK_PLAN_SHA256, CHECKOUT_SDK_PLAN_SHA256)


def _split_preprocessor(bootstrap: dict[str, object]) -> bool:
    files = bootstrap["source_inputs"]["files"]
    return all(f"toolchain/{name}.cc" in files for name in PREPROCESSOR_MODULES)

def _split_ir(bootstrap: dict[str, object]) -> bool:
    files = bootstrap["source_inputs"]["files"]
    return all(f"toolchain/{name}.cc" in files for name in IR_MODULES)



def _split_compiler(bootstrap: dict[str, object]) -> bool:
    files = bootstrap["source_inputs"]["files"]
    return all(f"toolchain/{name}.cc" in files for name in (*EMIT_MODULES, *FRONTEND_MODULES))


def _split_machine(bootstrap: dict[str, object]) -> bool:
    files = bootstrap["source_inputs"]["files"]
    return all(f"toolchain/{name}.cc" in files for group in MACHINE_MODULES.values() for name in group)


def _publication_build_plan(
    checked_plan: dict[str, object], bootstrap: dict[str, object], *, include_sdk_verifier: bool,
) -> dict[str, object]:
    if _split_preprocessor(bootstrap):
        return _checkout_build_plan(
            checked_plan, include_sdk_verifier=include_sdk_verifier, include_ir=_split_ir(bootstrap),
            include_compiler_modules=_split_compiler(bootstrap),
            include_machine_modules=_split_machine(bootstrap),
        )
    return _candidate_build_plan(checked_plan, include_sdk_verifier=include_sdk_verifier)


def _bootstrap_stage_paths(
    stage: Path, *, include_sdk_verifier: bool = False, split_preprocessor: bool = False, split_ir: bool = False, split_compiler: bool = False, split_machine: bool = False,
) -> tuple[dict[str, Path], dict[str, Path]]:
    names = (*BOOTSTRAP_OBJECT_NAMES, CUPIDBUILD_SDK_SOURCE_NAME) if include_sdk_verifier else BOOTSTRAP_OBJECT_NAMES
    if split_preprocessor:
        names += PREPROCESSOR_MODULES
    if split_ir:
        names += IR_MODULES
    if split_compiler:
        names += (*EMIT_MODULES, *FRONTEND_MODULES)
    if split_machine:
        names += tuple(name for group in MACHINE_MODULES.values() for name in group)
    objects = {name: stage / f"{name}.o" for name in names}
    tools = {name: stage / f"{name}.elf" for name in TOOL_NAMES}
    return objects, tools


def _stage_sdk_author_request(
    workspace: Path,
    worker: Path,
    prefix: bytes,
    observations: Sequence[Sequence[str]],
    bootstrap_snapshot_sha256: str,
    seed_path: str,
    lanes: Sequence[tuple[dict[str, Path], dict[str, Path]]],
    *,
    checkout: Path | None = None,
) -> None:
    payload = bytearray(b"CUPARQ3\n")
    _append_author_bytes(payload, prefix)
    for names in observations:
        payload.extend(struct.pack("<I", len(names)))
        for name in names:
            _append_author_bytes(payload, name.encode("ascii"))
    _append_author_seed_reference(payload, bootstrap_snapshot_sha256, seed_path)
    for (first, second), directory in zip(
        lanes, ("source/contract-stage-", "source/contract-stage-", "bootstrap/stage-", "bootstrap/stage-"),
        strict=True,
    ):
        if first.keys() != second.keys():
            raise ContractError("SDK author stage inventories differ")
        payload.extend(struct.pack("<I", len(first)))
        for name, first_path in sorted(first.items()):
            second_path = second[name]
            if (
                first_path.parent != workspace / (directory + "three")
                or second_path.parent != workspace / (directory + "four")
                or first_path.name != second_path.name
            ):
                raise ContractError(f"SDK author stage paths differ for {name}")
            _append_author_bytes(payload, name.encode("ascii"))
            _append_author_bytes(payload, first_path.name.encode("ascii"))
    with (workspace / "sdk-author.plan").open("xb") as plan:
        plan.write(payload)
    _run_clean(
        ToolRunner(workspace), worker,
        ("stage-author-request", workspace, hashlib.sha256(payload).hexdigest(),
         *((checkout,) if checkout else ())),
        "CupidBuild for the SDK author request", 360,
    )


def _checked_manifest_author_bytes(
    source_root: Path,
    bootstrap_stage_three: Path,
    bootstrap_stage_four: Path,
    workspace: Path,
    manifest: Path,
    manifest_relative: str,
    report: dict[str, object],
    artifacts: Sequence[Path],
    stage_three_objects: dict[str, Path],
    stage_four_objects: dict[str, Path],
    stage_three_executables: dict[str, Path],
    stage_four_executables: dict[str, Path],
    *, stage_worker: Path | None = None,
    source_bundle: tuple[Path, str] | None = None,
    workers: int = 2,
    checkout: Path | None = None,
) -> bytes:
    try:
        seed = freeze_seed_inputs(
            manifest, workspace / "manifest-author-seed"
        )
    except (BootstrapError, OSError) as error:
        raise ContractError(
            f"manifest author seed capture failed: {error}"
        ) from error

    bootstrap = report.get("bootstrap")
    if not isinstance(bootstrap, dict):
        raise ContractError("manifest author bootstrap evidence differs")
    seed_record = bootstrap.get("seed_manifest")
    source_inputs = bootstrap.get("source_inputs")
    inputs = report.get("inputs")
    if (
        not isinstance(seed_record, dict)
        or seed_record.get("path") != manifest_relative
        or seed_record.get("sha256") != seed.manifest_sha256
        or not isinstance(source_inputs, dict)
        or not isinstance(source_inputs.get("files"), dict)
        or not isinstance(inputs, dict)
    ):
        raise ContractError("manifest author evidence differs")

    _require_inputs_unchanged(checkout or source_root, inputs)

    bootstrap_files = source_inputs["files"]
    include_sdk_verifier = bootstrap.get("build_plan_sha256") in SDK_PRODUCER_PLANS
    bootstrap_stage_three_objects, bootstrap_stage_three_tools = (
        _bootstrap_stage_paths(bootstrap_stage_three, include_sdk_verifier=include_sdk_verifier,
                               split_preprocessor=_split_preprocessor(bootstrap), split_ir=_split_ir(bootstrap),
                               split_compiler=_split_compiler(bootstrap), split_machine=_split_machine(bootstrap))
    )
    bootstrap_stage_four_objects, bootstrap_stage_four_tools = (
        _bootstrap_stage_paths(bootstrap_stage_four, include_sdk_verifier=include_sdk_verifier,
                               split_preprocessor=_split_preprocessor(bootstrap), split_ir=_split_ir(bootstrap),
                               split_compiler=_split_compiler(bootstrap), split_machine=_split_machine(bootstrap))
    )
    lanes = (
        (stage_three_objects, stage_four_objects),
        (stage_three_executables, stage_four_executables),
        (bootstrap_stage_three_objects, bootstrap_stage_four_objects),
        (bootstrap_stage_three_tools, bootstrap_stage_four_tools),
    )
    seed_context = _manifest_seed_context(seed)
    request_path = workspace / "toolchain-manifest-author-request.bin"
    if stage_worker is not None:
        prefix = MANIFEST_CAPTURED_AUTHOR_MAGIC + seed_context
        observations = (
            sorted(path.name for path in artifacts),
            sorted(inputs),
            sorted(bootstrap_files),
        )
        with (workspace / "manifest-author-seed" / "manifest.json").open("xb") as captured_manifest:
            captured_manifest.write(seed.manifest_bytes)
        _stage_sdk_author_request(
            workspace, stage_worker, prefix, observations, source_inputs.get("sha256"), manifest_relative, lanes,
            checkout=checkout,
        )
    else:
        seed_observations = tuple(
            (seed.tools[name].name, 1, len(contents), hashlib.sha256(contents).hexdigest())
            for name, contents in seed.artifact_bytes
        )
        artifact_observations = tuple(
            (path.name, 1, path.stat().st_size, _sha256(path))
            for path in sorted(artifacts, key=lambda value: value.name)
        )
        input_observations = tuple(
            (
                logical_path,
                1,
                source_root.joinpath(*PurePosixPath(logical_path).parts).stat().st_size,
                _sha256(source_root.joinpath(*PurePosixPath(logical_path).parts)),
            )
            for logical_path, record in sorted(inputs.items())
            if isinstance(logical_path, str) and isinstance(record, dict)
        )
        bootstrap_snapshot = _manifest_author_bootstrap_snapshot(source_root, bootstrap_files)
        bootstrap_observations = tuple(
            (logical_path, 1, record["size"], record["sha256"])
            for logical_path, record in bootstrap_snapshot.items()
        )
        facts = (
            artifact_observations, input_observations, bootstrap_observations,
            _snapshot_sha256(bootstrap_snapshot), manifest_relative, seed.manifest_bytes, seed_observations,
        )
        pair_kinds = ("contract object", "contract executable", "bootstrap object", "bootstrap tool")
        pairs = tuple(_capture_stage_pairs(first, second, kind)
                      for (first, second), kind in zip(lanes, pair_kinds, strict=True))
        request_path.write_bytes(_manifest_author_request(*facts, *pairs, seed_context=seed_context))
    windows_startup = inputs.get(WINDOWS_MANIFEST_AUTHOR_STARTUP)
    startup_digest = windows_startup.get("sha256") if isinstance(windows_startup, dict) else None
    executable = _build_manifest_author(
        source_root,
        bootstrap_stage_four,
        source_root / "manifest-author-build",
        stage_worker=stage_worker,
        source_bundle=source_bundle,
        startup_digest=startup_digest,
        workers=workers,
        checkout=checkout,
    )
    try:
        require_live_seed_inputs(seed)
        if stage_worker is not None:
            author_runner = stage_worker
            if _is_windows_host():
                if source_bundle is None:
                    raise ContractError("CupidBuild requires the frozen source bundle for the Windows author runner")
                author_runner = _build_windows_sdk_author_runner(
                    workspace, stage_worker, source_bundle, inputs, workers, checkout=checkout,
                )
            _run_clean(
                ToolRunner(workspace), author_runner, ("run-author", workspace),
                "CupidBuild for the SDK manifest author invocation", 420,
            )
            require_live_seed_inputs(seed)
            _require_inputs_unchanged(checkout or source_root, inputs)
            return (workspace / "publication" / "manifest.json").read_bytes()
        result = ToolRunner(source_root).run(
            executable, ("author", request_path), 360
        )
        require_live_seed_inputs(seed)
        _require_inputs_unchanged(checkout or source_root, inputs)
    except (BootstrapError, OSError, subprocess.TimeoutExpired) as error:
        raise ContractError(
            f"Toolchain manifest author could not run: {error}"
        ) from error
    if result.returncode != 0 or result.stderr:
        detail = result.stderr.strip() or result.stdout.strip()
        suffix = f": {detail}" if detail else ""
        raise ContractError(
            "Toolchain manifest author failed with status "
            f"{result.returncode}{suffix}"
        )
    try:
        return result.stdout.encode("ascii")
    except UnicodeEncodeError as error:
        raise ContractError(
            "Toolchain manifest author output is not ASCII"
        ) from error


def _expected_artifact_names() -> tuple[str, ...]:
    return tuple(plan.artifact for plan in CONTRACT_PLANS) + (
        "cupidc-runtime-contract.elf",
        *tuple(TOOL_PUBLIC_NAMES[name] for name in TOOL_NAMES),
    )


def _valid_sha256(value: object) -> bool:
    return (
        isinstance(value, str)
        and len(value) == 64
        and all(character in "0123456789abcdef" for character in value)
    )


def _valid_digest_size_record(
    value: object, *, require_nonzero: bool = False
) -> bool:
    if not isinstance(value, dict) or set(value) != {"sha256", "size"}:
        return False
    size = value.get("size")
    return (
        _valid_sha256(value.get("sha256"))
        and not isinstance(size, bool)
        and isinstance(size, int)
        and size >= (1 if require_nonzero else 0)
        and size <= 0xFFFFFFFFFFFFFFFF
    )


def _snapshot_sha256(inventory: dict[str, dict[str, object]]) -> str:
    encoded = json.dumps(
        inventory,
        sort_keys=True,
        separators=(",", ":"),
        ensure_ascii=True,
    ).encode("ascii")
    return hashlib.sha256(encoded).hexdigest()


def _valid_logical_path(value: object) -> bool:
    if not isinstance(value, str) or not value or "\\" in value:
        return False
    path = PurePosixPath(value)
    return (
        not path.is_absolute()
        and path.as_posix() == value
        and all(part not in {"", ".", ".."} for part in path.parts)
    )


def _tool_fixed_point_record(
    *, include_sdk_verifier: bool = False, split_preprocessor: bool = False, split_ir: bool = False, split_compiler: bool = False, split_machine: bool = False,
) -> dict[str, object]:
    return {
        "all_equal": True,
        "c_objects": len(BOOTSTRAP_OBJECT_NAMES) - 1 + int(include_sdk_verifier)
                     + (len(PREPROCESSOR_MODULES) if split_preprocessor else 0)
                     + (len(IR_MODULES) if split_ir else 0)
                     + (len(EMIT_MODULES) + len(FRONTEND_MODULES) if split_compiler else 0)
                     + (sum(map(len, MACHINE_MODULES.values())) if split_machine else 0),
        "compared_generations": list(CONVERGED_GENERATIONS),
        "startup_objects": 1,
        "tool_images": len(TOOL_NAMES),
    }


def _validate_bootstrap_record(value: object) -> dict[str, object]:
    if not isinstance(value, dict) or set(value) != {
        "build_plan_sha256",
        "seed_manifest",
        "source_inputs",
    }:
        raise ContractError("published bootstrap record differs")
    if not _valid_sha256(value.get("build_plan_sha256")):
        raise ContractError("published bootstrap build plan differs")

    seed_manifest = value.get("seed_manifest")
    if (
        not isinstance(seed_manifest, dict)
        or set(seed_manifest) != {"path", "sha256"}
        or not _valid_logical_path(seed_manifest.get("path"))
        or not _valid_sha256(seed_manifest.get("sha256"))
    ):
        raise ContractError("published bootstrap seed record differs")

    source_inputs = value.get("source_inputs")
    if (
        not isinstance(source_inputs, dict)
        or set(source_inputs) != {"count", "files", "sha256"}
    ):
        raise ContractError("published bootstrap input inventory differs")
    count = source_inputs.get("count")
    files = source_inputs.get("files")
    if (
        isinstance(count, bool)
        or not isinstance(count, int)
        or count < 1
        or not isinstance(files, dict)
        or count != len(files)
        or any(
            not _valid_logical_path(path)
            or not isinstance(record, dict)
            or set(record) != {"sha256", "size"}
            or not _valid_sha256(record.get("sha256"))
            or isinstance(record.get("size"), bool)
            or not isinstance(record.get("size"), int)
            or record["size"] < 0
            for path, record in files.items()
        )
        or not _valid_sha256(source_inputs.get("sha256"))
        or _snapshot_sha256(files) != source_inputs["sha256"]
    ):
        raise ContractError("published bootstrap input inventory differs")
    if (MANIFEST_AUTHOR_SOURCE in files) != (value["build_plan_sha256"] in SDK_PRODUCER_PLANS):
        raise ContractError("published bootstrap build plan and SDK source differ")
    return value


def verify_publication(output: Path) -> dict[str, object]:
    if output.is_symlink() or not output.is_dir():
        raise ContractError("published contract cohort is not a directory")
    manifest = output / "manifest.json"
    if manifest.is_symlink() or not manifest.is_file():
        raise ContractError("published contract manifest is missing")

    def artifact_matches(name: str, size: int, digest: str) -> bool:
        path = output / name
        return (
            not path.is_symlink()
            and path.is_file()
            and path.stat().st_size == size
            and _sha256(path) == digest
        )

    return _verify_publication_contents(
        manifest.read_bytes(),
        lambda: {path.name for path in output.iterdir()},
        artifact_matches,
    )


def _verify_publication_contents(
    manifest: bytes,
    member_names: Callable[[], set[str]],
    artifact_matches: Callable[[str, int, str], bool],
) -> dict[str, object]:
    report = _parse_publication_manifest(manifest)
    if member_names() != set(_expected_artifact_names()) | {"manifest.json"}:
        raise ContractError("published contract directory is incomplete")
    for record in sorted(report["artifacts"], key=lambda item: item["path"]):
        name = record["path"]
        if not artifact_matches(name, record["size"], record["sha256"]):
            raise ContractError(f"published contract artifact differs: {name}")
    return report


def _parse_publication_manifest(manifest: bytes) -> dict[str, object]:
    expected_names = set(_expected_artifact_names())
    try:
        report = json.loads(manifest.decode("ascii"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise ContractError(
            f"published contract manifest is invalid: {error}"
        ) from error
    if not isinstance(report, dict):
        raise ContractError("published contract manifest is not an object")
    expected_report_keys = {
        "artifacts",
        "bootstrap",
        "comparisons",
        "input_count",
        "inputs",
        "object_comparisons",
        "schema",
        "status",
        "target",
        "tool_fixed_point",
    }
    if (
        set(report) != expected_report_keys
        or report.get("schema") != REPORT_SCHEMA
        or report.get("status") != "pass"
        or report.get("target")
        != {
            "architecture": "i386",
            "entry": TARGET_ENTRY,
            "linkage": "static",
            "operating_system": "linux",
        }
    ):
        raise ContractError("published contract manifest metadata differs")
    bootstrap = _validate_bootstrap_record(report.get("bootstrap"))
    include_sdk_verifier = bootstrap["build_plan_sha256"] in SDK_PRODUCER_PLANS
    inputs = report.get("inputs")
    input_count = report.get("input_count")
    if (
        not isinstance(inputs, dict)
        or isinstance(input_count, bool)
        or not isinstance(input_count, int)
        or input_count != len(inputs)
        or any(
            not isinstance(path, str)
            or not path
            or not _valid_digest_size_record(record)
            for path, record in inputs.items()
        )
    ):
        raise ContractError("published contract input inventory differs")
    if SDK_STAGE_LINK_SOURCE in inputs and not include_sdk_verifier:
        raise ContractError("SDK linker input requires the verifier-enabled producer")
    fixed_point = report.get("tool_fixed_point")
    if fixed_point != _tool_fixed_point_record(
        include_sdk_verifier=include_sdk_verifier, split_preprocessor=_split_preprocessor(bootstrap), split_ir=_split_ir(bootstrap),
        split_compiler=_split_compiler(bootstrap), split_machine=_split_machine(bootstrap),
    ):
        raise ContractError("published Toolchain fixed-point record differs")

    records = report.get("artifacts")
    if not isinstance(records, list):
        raise ContractError("published contract artifact inventory is absent")
    records_by_name: dict[str, dict[str, object]] = {}
    for record in records:
        if (
            not isinstance(record, dict)
            or set(record) != {"path", "sha256", "size"}
        ):
            raise ContractError("published contract artifact record differs")
        name = record.get("path")
        size = record.get("size")
        if (
            not isinstance(name, str)
            or name != Path(name).name
            or name in records_by_name
            or not _valid_sha256(record.get("sha256"))
            or isinstance(size, bool)
            or not isinstance(size, int)
            or size < 0
        ):
            raise ContractError("published contract artifact record differs")
        records_by_name[name] = record
    if set(records_by_name) != expected_names:
        raise ContractError("published contract artifact inventory differs")

    comparisons = report.get("comparisons")
    expected_comparisons = {
        plan.name: plan.artifact for plan in CONTRACT_PLANS
    }
    expected_comparisons["runtime"] = "cupidc-runtime-contract.elf"
    if (
        not isinstance(comparisons, dict)
        or set(comparisons) != set(expected_comparisons)
        or any(
            not _valid_sha256(digest) or
            digest != records_by_name[expected_comparisons[name]]["sha256"]
            for name, digest in comparisons.items()
        )
    ):
        raise ContractError("published contract comparison record differs")

    object_comparisons = report.get("object_comparisons")
    expected_object_comparisons = {
        plan.name for plan in CONTRACT_PLANS
    } | {"as_elf", "runtime"}
    # Earlier SDKs shipped the disassembler modules before the object tests split.
    module_inputs = {*CONTRACT_MODULES.values(), *CONTRACT_MODULE_HEADERS}
    if module_inputs.intersection(inputs):
        if not any(path.startswith("toolchain/tests/cupidc_object/") for path in inputs):
            module_inputs = {path for path in module_inputs if "/cupiddis/" in path}
        if not module_inputs.issubset(inputs):
            raise ContractError("published contract module inputs differ")
        expected_object_comparisons.update(
            name for name, path in CONTRACT_MODULES.items() if path in module_inputs
        )
    if (
        not isinstance(object_comparisons, dict)
        or set(object_comparisons) != expected_object_comparisons
        or any(
            not isinstance(name, str)
            or not _valid_digest_size_record(record, require_nonzero=True)
            for name, record in object_comparisons.items()
        )
    ):
        raise ContractError(
            "published contract object comparison record differs"
        )
    return report


def verify_publication_inputs(
    root: Path, report: dict[str, object]
) -> None:
    root = root.resolve()
    expected = report.get("inputs")
    if not isinstance(expected, dict):
        raise ContractError("published contract input inventory differs")
    actual = _snapshot_contract_inputs(
        root, _contract_input_paths(root, include_sdk_link_worker=SDK_STAGE_LINK_SOURCE in expected),
    )
    if actual != expected:
        raise ContractError(
            "published contract inputs differ from the live source"
        )

    bootstrap = _validate_bootstrap_record(report.get("bootstrap"))
    seed_record = bootstrap["seed_manifest"]
    if not isinstance(seed_record, dict):
        raise ContractError("published bootstrap seed record differs")
    logical_manifest = seed_record["path"]
    if not isinstance(logical_manifest, str):
        raise ContractError("published bootstrap seed record differs")
    manifest = root.joinpath(*PurePosixPath(logical_manifest).parts)
    if manifest.is_symlink():
        raise ContractError("published bootstrap seed is now a symlink")
    try:
        resolved_manifest = manifest.resolve(strict=True)
        resolved_manifest.relative_to(root)
    except (OSError, ValueError) as error:
        raise ContractError(
            "published bootstrap seed is unavailable"
        ) from error
    if not resolved_manifest.is_file():
        raise ContractError(
            "published bootstrap seed is unavailable"
        )
    try:
        seed_inputs = verify_seed_inputs(resolved_manifest)
        if seed_inputs.manifest_sha256 != seed_record["sha256"]:
            raise ContractError(
                "published bootstrap seed differs from the live source"
            )
        seed_data = seed_inputs.manifest
        build_plan = (
            seed_data.get("build_plan")
            if isinstance(seed_data, dict)
            else None
        )
        if not isinstance(build_plan, dict):
            raise ContractError("published bootstrap seed build plan differs")
        include_sdk_verifier = bootstrap["build_plan_sha256"] in SDK_PRODUCER_PLANS
        live_plan = _publication_build_plan(build_plan, bootstrap, include_sdk_verifier=include_sdk_verifier)
        if _build_plan_sha256(live_plan) != bootstrap["build_plan_sha256"]:
            raise ContractError("published bootstrap build plan differs from the live seed")
        live_bootstrap_inputs = capture_source_snapshot(
            root, live_plan, windows_utf8=True,
            windows_long_paths=("toolchain/hosted/i386-windows/utf8_long_path_start.asm"
                                in bootstrap["source_inputs"]["files"]),
            windows_user_link_aliases=("toolchain/hosted/i386-windows/final_path_start.asm"
                                      in bootstrap["source_inputs"]["files"]),
            windows_observer_workers=True,
        )
    except (
        BootstrapError,
        OSError,
        UnicodeError,
        json.JSONDecodeError,
    ) as error:
        raise ContractError(
            f"published bootstrap inputs could not be verified: {error}"
        ) from error

    source_inputs = bootstrap["source_inputs"]
    if not isinstance(source_inputs, dict):
        raise ContractError("published bootstrap input inventory differs")
    expected_bootstrap_inputs = source_inputs.get("files")
    if live_bootstrap_inputs != expected_bootstrap_inputs:
        raise ContractError(
            "published bootstrap inputs differ from the live source"
        )


def _validate_replaceable_legacy_publication(output: Path) -> None:
    expected_names = set(_expected_artifact_names())
    expected_members = expected_names | {"manifest.json"}
    if output.is_symlink() or not output.is_dir():
        raise ContractError("legacy contract output is not a directory")
    members = tuple(output.iterdir())
    if (
        {path.name for path in members} != expected_members
        or any(path.is_symlink() or not path.is_file() for path in members)
    ):
        raise ContractError("legacy contract output is incomplete")
    try:
        report = json.loads(
            (output / "manifest.json").read_text(encoding="ascii")
        )
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise ContractError("legacy contract manifest is invalid") from error
    if (
        not isinstance(report, dict)
        or report.get("schema") not in LEGACY_REPORT_SCHEMAS
    ):
        raise ContractError("legacy contract manifest schema differs")
    records = report.get("artifacts")
    if not isinstance(records, list):
        raise ContractError("legacy contract artifact inventory is absent")
    records_by_name: dict[str, dict[str, object]] = {}
    for record in records:
        if (
            not isinstance(record, dict)
            or set(record) != {"path", "sha256", "size"}
        ):
            raise ContractError("legacy contract artifact record differs")
        name = record.get("path")
        size = record.get("size")
        if (
            not isinstance(name, str)
            or name != Path(name).name
            or name in records_by_name
            or not _valid_sha256(record.get("sha256"))
            or isinstance(size, bool)
            or not isinstance(size, int)
            or size < 0
        ):
            raise ContractError("legacy contract artifact record differs")
        records_by_name[name] = record
    if set(records_by_name) != expected_names:
        raise ContractError("legacy contract artifact inventory differs")
    for name, record in records_by_name.items():
        artifact = output / name
        if (
            artifact.stat().st_size != record["size"]
            or _sha256(artifact) != record["sha256"]
        ):
            raise ContractError(f"legacy contract artifact differs: {name}")


def _validate_output_target(root: Path, output: Path) -> Path:
    root = root.resolve()
    if output.is_symlink():
        raise ContractError("contract output path is a symlink")
    output = output.resolve()
    try:
        relative = output.relative_to(root)
    except ValueError as error:
        raise ContractError(
            "contract output must stay inside the source root"
        ) from error
    if (
        len(relative.parts) < 2
        or relative.name != "cupidc-contracts"
    ):
        raise ContractError(
            "contract output must be a dedicated cupidc-contracts directory"
        )
    if output.exists():
        try:
            verify_publication(output)
        except ContractError:
            try:
                _validate_replaceable_legacy_publication(output)
            except (ContractError, OSError) as legacy_error:
                raise ContractError(
                    "existing contract output is not a complete cohort"
                ) from legacy_error
    return output


def _resolve_manifest(root: Path, manifest: Path) -> tuple[Path, str]:
    root = root.resolve()
    if manifest.is_symlink():
        raise ContractError("bootstrap seed manifest is a symlink")
    try:
        resolved = manifest.resolve(strict=True)
        relative = resolved.relative_to(root).as_posix()
    except (OSError, ValueError) as error:
        raise ContractError(
            "bootstrap seed manifest must stay inside the source root"
        ) from error
    if not resolved.is_file():
        raise ContractError("bootstrap seed manifest is not a file")
    return resolved, relative


def _require_report_manifest(
    report: dict[str, object], manifest: Path, logical_manifest: str
) -> None:
    bootstrap = _validate_bootstrap_record(report.get("bootstrap"))
    seed_record = bootstrap.get("seed_manifest")
    if (
        not isinstance(seed_record, dict)
        or seed_record.get("path") != logical_manifest
        or seed_record.get("sha256") != _sha256(manifest)
    ):
        raise ContractError(
            "published cohort belongs to a different bootstrap seed"
        )


def publish_directory(
    staging: Path,
    output: Path,
    required_names: Sequence[str],
    source_root: Path,
    *,
    behavior_request: object | None = None,
) -> None:
    required = set(required_names)
    if staging.is_symlink() or not staging.is_dir():
        raise ContractError("contract publication is not a directory")
    actual = {path.name for path in staging.iterdir()}
    if actual != required or any(
        path.is_symlink() or not path.is_file()
        for path in staging.iterdir()
    ):
        raise ContractError("contract publication is incomplete")
    output = _validate_output_target(source_root, output)
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.is_symlink() or (output.exists() and not output.is_dir()):
        raise ContractError("contract output path is invalid")
    backup = output.with_name(
        f".{output.name}.backup-{os.getpid()}"
    )
    if backup.exists() or backup.is_symlink():
        raise ContractError("contract publication backup already exists")
    _require_behavior_request_live(behavior_request)
    moved_old = False
    try:
        if output.exists():
            output.replace(backup)
            moved_old = True
        staging.replace(output)
    except OSError as error:
        restore_error: OSError | None = None
        if moved_old and not output.exists() and backup.exists():
            try:
                backup.replace(output)
            except OSError as caught:
                restore_error = caught
        if restore_error is not None:
            raise ContractError(
                "could not publish contract cohort "
                f"({error}); the previous cohort could not be restored "
                f"({restore_error}) and remains recoverable at {backup}"
            ) from error
        if moved_old and backup.exists():
            raise ContractError(
                "could not publish contract cohort "
                f"({error}); the previous cohort remains at {backup}"
            ) from error
        raise ContractError(
            f"could not publish contract cohort: {error}"
        ) from error
    if moved_old:
        try:
            shutil.rmtree(backup)
        except OSError as error:
            print(
                "CupidC toolchain contracts: published the new cohort, "
                f"but the previous backup remains at {backup}: {error}",
                file=sys.stderr,
                flush=True,
            )



def _capture_behavior_request(root, manifest, behavior_release):
    if behavior_release is None:
        return None
    try:
        try:
            from tools.bootstrap_stage_release import capture_seed_behavior_release
        except ModuleNotFoundError:
            from bootstrap_stage_release import capture_seed_behavior_release
        path, _relative = _resolve_manifest(root, behavior_release)
        return capture_seed_behavior_release(path, verify_seed_inputs(manifest))
    except (BootstrapError, ContractError, OSError) as error:
        raise ContractError(f"behavior release is invalid: {error}") from error



def _require_behavior_publication_tools(report, request):
    if request is None:
        return
    expected = {TOOL_PUBLIC_NAMES[role]: {"size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
                for role, data in request.linux_seed.artifact_bytes}
    actual = {row["path"]: {"size": row["size"], "sha256": row["sha256"]}
              for row in report["artifacts"] if row["path"] in expected}
    if actual != expected:
        raise ContractError("published behavior tools differ from reviewed seed cohort")



def _require_behavior_request_live(request):
    if request is not None:
        try:
            request.require_live()
        except (BootstrapError, OSError) as error:
            raise ContractError(f"behavior release changed before publication: {error}") from error


def _windows_sdk_root(root: Path) -> str | None:
    if os.name == "nt":
        return str(root)
    if sys.platform != "linux" or "microsoft" not in os.uname().release.lower():
        return None
    translator = shutil.which("wslpath")
    if translator is None:
        return None
    translation = subprocess.run(
        (translator, "-w", root), capture_output=True, encoding="utf-8", timeout=20,
    )
    mapped = translation.stdout.strip()
    if translation.returncode == 0 and re.match(r"^[A-Za-z]:[\\/]", mapped):
        return mapped
    return None


def _freeze_windows_sdk_publisher(root: Path, workspace: Path, behavior_request) -> Path:
    try:
        from tools.bootstrap_stage_release import capture_seed_behavior_release
    except ModuleNotFoundError:
        from bootstrap_stage_release import capture_seed_behavior_release
    windows = verify_seed_inputs(root / "bootstrap/seeds/i386-windows/manifest.json")
    paired = capture_seed_behavior_release(behavior_request.path, behavior_request.linux_seed, windows)
    if paired.payload != behavior_request.payload:
        raise ContractError("the reviewed release changed before SDK publication")
    contents = dict(windows.artifact_bytes)["cupidbuild"]
    release = json.loads(paired.payload)
    approved = next(row for row in release["artifacts"]
                    if row["format"] == "pe32" and row["name"] == "cupidbuild")
    if (len(contents), hashlib.sha256(contents).hexdigest()) != (approved["size"], approved["sha256"]):
        raise ContractError("the Windows SDK publisher differs from the reviewed seed")
    # The reviewed seed predates the extra CupidDis comparison records.
    # Use its tools to build the same current reader as the host Make target.
    build = subprocess.run(
        ("make.exe", "-f", "bootstrap/host/Makefile", "publisher", "OS=Windows_NT"),
        cwd=root, capture_output=True, text=True, timeout=1800,
        env={**os.environ, "MAKEFLAGS": ""},
    )
    if build.returncode:
        raise ContractError(f"could not build the Windows SDK publisher: {build.stderr.strip()}")
    contents = (root / "build/host-i386-windows/cupidbuild.exe").read_bytes()
    executable = workspace / "publish-sdk.exe"
    with executable.open("xb") as stream:
        stream.write(contents)
    if os.name != "nt":
        executable.chmod(0o700)
    return executable


def _publish_prepared_sdk(root: Path, publication: Path, output: Path,
                          verifier: Path, behavior_request, report: dict[str, object]) -> bool:
    backup = output.with_name(f".{output.name}.backup-{os.getpid()}").relative_to(root).as_posix()
    try:
        windows_root = _windows_sdk_root(root)
        arguments = ("publish-sdk", "--root", windows_root or root,
                     "--candidate", publication.relative_to(root).as_posix(),
                     "--output", output.relative_to(root).as_posix(), "--backup", backup,
                     "--seed-release", behavior_request.path.relative_to(root).as_posix(),
                     "--retire-backup")
        if windows_root is not None:
            try:
                publisher = _freeze_windows_sdk_publisher(root, publication.parent, behavior_request)
                execution = subprocess.run((publisher, *arguments), cwd=root, text=True,
                                           capture_output=True, timeout=360)
            except OSError as error:
                if os.name == "nt" or error.errno not in (errno.ENOEXEC, errno.ENOSYS):
                    raise
                observed = _run_clean(
                    ToolRunner(root), verifier,
                    ("verify-sdk", "--root", root, "--output", publication.relative_to(root).as_posix(),
                     "--seed-release", behavior_request.path.relative_to(root).as_posix()),
                    "CupidBuild for the staged SDK", 180, capture_stdout=True,
                )
                _require_sdk_verification_report(observed, report)
                publish_directory(publication, output, _expected_artifact_names() + ("manifest.json",),
                                  root, behavior_request=behavior_request)
                return False
        else:
            execution = ToolRunner(root).run(verifier, arguments, 360)
    except (BootstrapError, OSError, subprocess.TimeoutExpired) as error:
        raise ContractError(f"CupidBuild SDK publication could not run: {error}") from error
    diagnostic = execution.stderr.strip()
    backup_warning = f"Cupid SDK backup remains at {backup}"
    if execution.returncode != 0 or (diagnostic and diagnostic != backup_warning):
        raise ContractError(f"CupidBuild SDK publication failed: {diagnostic or execution.returncode}")
    if diagnostic:
        print(diagnostic, file=sys.stderr, flush=True)
    _require_sdk_verification_report(execution.stdout, report)
    return True


def _require_sdk_verification_report(observed: str, report: dict[str, object]) -> None:
    artifacts = report["artifacts"]
    expected = {
        "artifact_count": len(artifacts),
        "artifact_total_bytes": sum(artifact["size"] for artifact in artifacts),
        "bootstrap_source_input_count": report["bootstrap"]["source_inputs"]["count"],
        "input_count": report["input_count"],
        "schema": "cupid.toolchain-manifest-verification.v1",
    }
    try:
        actual = json.loads(observed)
    except ValueError as error:
        raise ContractError("CupidBuild returned an invalid SDK publication report") from error
    if actual != expected:
        raise ContractError("CupidBuild verified a different SDK cohort")


def _require_sdk_oracle_agreement(
    report: dict[str, object],
    authored_report: bytes,
    bootstrap_output: Path,
    stage_three: tuple[dict[str, Path], dict[str, Path]],
    stage_four: tuple[dict[str, Path], dict[str, Path]],
    *,
    include_sdk_verifier: bool,
) -> None:
    stage_three_objects, stage_three_executables = stage_three
    stage_four_objects, stage_four_executables = stage_four
    object_digests = _compare_stage_files(stage_three_objects, stage_four_objects, "contract object")
    object_comparisons = {
        name: {"sha256": digest, "size": stage_four_objects[name].stat().st_size}
        for name, digest in object_digests.items()
    }
    comparisons = _compare_stage_files(stage_three_executables, stage_four_executables,
                                      "contract executable")
    split_preprocessor = _split_preprocessor(report["bootstrap"])
    split_ir = _split_ir(report["bootstrap"])
    split_compiler = _split_compiler(report["bootstrap"])
    split_machine = _split_machine(report["bootstrap"])
    bootstrap_three_objects, bootstrap_three_tools = _bootstrap_stage_paths(
        bootstrap_output / CONVERGED_GENERATIONS[0], include_sdk_verifier=include_sdk_verifier,
        split_preprocessor=split_preprocessor, split_ir=split_ir, split_compiler=split_compiler, split_machine=split_machine,
    )
    bootstrap_four_objects, bootstrap_four_tools = _bootstrap_stage_paths(
        bootstrap_output / CONVERGED_GENERATIONS[1], include_sdk_verifier=include_sdk_verifier,
        split_preprocessor=split_preprocessor, split_ir=split_ir, split_compiler=split_compiler, split_machine=split_machine,
    )
    _compare_stage_files(bootstrap_three_objects, bootstrap_four_objects, "bootstrap object")
    _compare_stage_files(bootstrap_three_tools, bootstrap_four_tools, "bootstrap tool")
    if report["object_comparisons"] != object_comparisons or report["comparisons"] != comparisons:
        raise ContractError("Toolchain manifest evidence differs from the independent Python comparison")

    report["tool_fixed_point"] = _tool_fixed_point_record(
        include_sdk_verifier=include_sdk_verifier, split_preprocessor=split_preprocessor, split_ir=split_ir, split_compiler=split_compiler, split_machine=split_machine,
    )
    oracle_report = (json.dumps(report, indent=2, sort_keys=True) + "\n").encode("ascii")
    if authored_report != oracle_report:
        raise ContractError("Toolchain manifest author output differs from the independent Python oracle")
    count = len(object_comparisons) + len(comparisons) + len(bootstrap_four_objects) + len(TOOL_NAMES)
    _announce(f"Cupid author and Python oracle agree on all {count} stage pairs")


def _bind_native_sdk_manifest(
    authored: bytes,
    bootstrap: dict[str, object],
    inputs: dict[str, dict[str, object]],
    runtime_digest: str | None,
) -> dict[str, object]:
    report = _parse_publication_manifest(authored)
    if report["bootstrap"] != bootstrap or report["inputs"] != inputs:
        raise ContractError("CupidBuild authored a different SDK source or seed snapshot")
    if runtime_digest is None or report["comparisons"]["runtime"] != runtime_digest:
        raise ContractError("CupidBuild authored a different SDK runtime from the checked executable")
    return report


def build_contracts(
    root: Path,
    manifest: Path,
    output: Path,
    workers: int = 2,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    behavior_release: Path | None = None,
    compare_oracle: bool = False,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise ContractError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise ContractError("Windows long-path selection must be Boolean")
    validate_plans(CONTRACT_PLANS)
    root = root.resolve()
    manifest, manifest_relative = _resolve_manifest(root, manifest)
    if workers < 1 or workers > 8:
        raise ContractError("contract worker count must be from 1 through 8")
    if not (root / "toolchain").is_dir():
        raise ContractError(f"source root has no toolchain: {root}")
    output = _validate_output_target(root, output)
    behavior_request = _capture_behavior_request(root, manifest, behavior_release)

    link_source = root / SDK_STAGE_LINK_SOURCE
    inputs = _contract_input_paths(
        root, include_sdk_link_worker=link_source.exists() or link_source.is_symlink(),
    )
    snapshot = _snapshot_contract_inputs(root, inputs)
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(
        prefix=f".{output.name}-build-", dir=output.parent
    ) as temporary:
        workspace = Path(temporary)
        bootstrap_output = workspace / "bootstrap"
        _announce("checked-seed bootstrap started")
        try:
            bootstrap_report = _bootstrap_for_manifest_author(
                manifest,
                root,
                bootstrap_output,
                **({"windows_long_paths": True} if windows_long_paths else {}),
                windows_user_link_aliases=windows_user_link_aliases,
                **({"release_request": behavior_request} if behavior_request is not None else {}),
            )
        except BootstrapError as error:
            raise ContractError(
                f"checked bootstrap failed: {error}"
            ) from error
        _announce("checked-seed bootstrap completed")
        _require_behavior_request_live(behavior_request)

        bootstrap_inputs = bootstrap_report.get("source_inputs")
        if (
            not isinstance(bootstrap_inputs, dict)
            or bootstrap_report.get("status")
            != "pending-fixed-point-author"
            or bootstrap_report.get("seed_manifest_sha256")
            != _sha256(manifest)
            or "comparisons" in bootstrap_report
        ):
            raise ContractError(
                "checked bootstrap report differs before author decision"
            )
        bootstrap_record: dict[str, object] = {
            "build_plan_sha256": bootstrap_report.get("candidate_build_plan_sha256"),
            "seed_manifest": {
                "path": manifest_relative,
                "sha256": bootstrap_report.get("seed_manifest_sha256"),
            },
            "source_inputs": bootstrap_inputs,
        }
        _validate_bootstrap_record(bootstrap_record)
        include_sdk_verifier = bootstrap_record["build_plan_sha256"] in SDK_PRODUCER_PLANS
        if include_sdk_verifier and SDK_STAGE_LINK_SOURCE not in snapshot:
            raise ContractError(f"contract input is missing: {SDK_STAGE_LINK_SOURCE}")
        if not include_sdk_verifier and link_source in inputs:
            inputs = tuple(path for path in inputs if path != link_source)
            del snapshot[SDK_STAGE_LINK_SOURCE]

        private_root = workspace / "source"
        worker = None
        bundle = None
        if include_sdk_verifier:
            bootstrap_files = bootstrap_inputs["files"]
            shared_inputs = bootstrap_files.keys() & snapshot.keys()
            if any(bootstrap_files[name] != snapshot[name] for name in shared_inputs):
                raise ContractError("SDK and bootstrap input snapshots disagree")
            source_snapshot = {**bootstrap_files, **snapshot}
            worker = _build_sdk_stage_link_worker(
                private_root, bootstrap_output / CONVERGED_GENERATIONS[1],
                private_root / "sdk-stage-link", root, source_snapshot,
            )
            request_digest = _write_sdk_source_bundle_request(workspace, source_snapshot)
            stage_three, stage_four, runtime_digest, bundle = _build_native_contract_cohort(
                private_root, worker, request_digest, workers, checkout=root,
            )
        else:
            _freeze_contract_inputs(root, private_root, inputs, snapshot, bootstrap_inputs["files"])
            stage_three = _build_contract_stage(
                private_root, bootstrap_output / CONVERGED_GENERATIONS[0],
                private_root / "contract-stage-three", "stage three", workers,
            )
            stage_four = _build_contract_stage(
                private_root, bootstrap_output / CONVERGED_GENERATIONS[1],
                private_root / "contract-stage-four", "stage four", workers,
            )
            runtime_digest = None
        stage_three_objects, stage_three_executables = stage_three
        stage_four_objects, stage_four_executables = stage_four
        if runtime_digest is None:
            _run_runtime_contract(
                private_root, stage_four_executables["runtime"], workspace
            )
        elif _sha256(stage_four_executables["runtime"]) != runtime_digest:
            raise ContractError("checked SDK runtime differs from the stage-four executable")
        _announce("hosted runtime contract passed")
        _require_inputs_unchanged(root, snapshot)
        _announce("live inputs still match the frozen build")
        _require_behavior_request_live(behavior_request)

        publication = workspace / "publication"
        if not include_sdk_verifier:
            publication.mkdir()
            for plan in CONTRACT_PLANS:
                shutil.copyfile(stage_four_executables[plan.name], publication / plan.artifact)
            shutil.copyfile(
                stage_four_executables["runtime"], publication / "cupidc-runtime-contract.elf",
            )
            for tool_name in TOOL_NAMES:
                shutil.copyfile(
                    bootstrap_output / CONVERGED_GENERATIONS[1] / f"{tool_name}.elf",
                    publication / TOOL_PUBLIC_NAMES[tool_name],
                )
        artifacts = [publication / name for name in _expected_artifact_names()]
        native_publication = worker is not None and behavior_request is not None
        need_oracle = compare_oracle or not native_publication
        report: dict[str, object] = {
            "bootstrap": bootstrap_record,
            "inputs": snapshot,
        }
        if need_oracle:
            report.update(
                artifacts=[_artifact_record(path) for path in sorted(artifacts, key=lambda path: path.name)],
                comparisons={name: _sha256(path) for name, path in sorted(stage_four_executables.items())},
                input_count=len(snapshot),
                object_comparisons={
                    name: {"sha256": _sha256(path), "size": path.stat().st_size}
                    for name, path in sorted(stage_four_objects.items())
                },
                schema=REPORT_SCHEMA,
                status="pass",
                target={"architecture": "i386", "entry": TARGET_ENTRY,
                        "linkage": "static", "operating_system": "linux"},
            )
        authored_report = _checked_manifest_author_bytes(
            private_root,
            bootstrap_output / CONVERGED_GENERATIONS[0],
            bootstrap_output / CONVERGED_GENERATIONS[1],
            workspace,
            manifest,
            manifest_relative,
            report,
            artifacts,
            stage_three_objects,
            stage_four_objects,
            stage_three_executables,
            stage_four_executables,
            stage_worker=worker,
            source_bundle=bundle,
            workers=workers,
            checkout=root if include_sdk_verifier else None,
        )
        if need_oracle:
            _require_sdk_oracle_agreement(
                report, authored_report, bootstrap_output, stage_three, stage_four,
                include_sdk_verifier=include_sdk_verifier,
            )
        if native_publication:
            report = _bind_native_sdk_manifest(authored_report, bootstrap_record, snapshot, runtime_digest)
            _announce("CupidBuild verified the SDK fixed point")
        _require_inputs_unchanged(root, snapshot)
        report_path = publication / "manifest.json"
        if worker is not None:
            if report_path.read_bytes() != authored_report:
                raise ContractError("staged SDK manifest changed after author verification")
        else:
            report_path.write_bytes(authored_report)
        _require_behavior_publication_tools(report, behavior_request)
        _require_behavior_request_live(behavior_request)
        if native_publication:
            native_install = _publish_prepared_sdk(
                root, publication, output,
                bootstrap_output / CONVERGED_GENERATIONS[1] / "cupidbuild.elf",
                behavior_request, report,
            )
            _announce("CupidBuild verified and installed the prepared SDK" if native_install
                      else "CupidBuild verified the prepared SDK")
        else:
            verify_publication(publication)
            verify_publication_inputs(root, report)
            required_names = _expected_artifact_names() + ("manifest.json",)
            publish_directory(
                publication, output, required_names, root,
                **({"behavior_request": behavior_request} if behavior_request is not None else {}),
            )
        _announce("published the complete contract cohort")
        return report



def ensure_contracts(
    root: Path,
    manifest: Path,
    output: Path,
    workers: int = 2,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    behavior_release: Path | None = None,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise ContractError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise ContractError("Windows long-path selection must be Boolean")
    root = root.resolve()
    if workers < 1 or workers > 8:
        raise ContractError("contract worker count must be from 1 through 8")
    if not (root / "toolchain").is_dir():
        raise ContractError(f"source root has no toolchain: {root}")
    manifest, manifest_relative = _resolve_manifest(root, manifest)
    output = _validate_output_target(root, output)
    behavior_request = _capture_behavior_request(root, manifest, behavior_release)
    if output.exists() or output.is_symlink():
        try:
            report = verify_publication(output)
            verify_publication_inputs(root, report)
            _require_report_manifest(report, manifest, manifest_relative)
            _require_behavior_publication_tools(report, behavior_request)
            if ("toolchain/hosted/i386-windows/utf8_long_path_start.asm"
                    in report["bootstrap"]["source_inputs"]["files"]) != windows_long_paths:
                raise ContractError("published Windows long-path profile differs")
            if ("toolchain/hosted/i386-windows/final_path_start.asm"
                    in report["bootstrap"]["source_inputs"]["files"]) != windows_user_link_aliases:
                raise ContractError("published Windows user-link alias profile differs")
        except ContractError:
            _announce("the published cohort is stale and will be rebuilt")
        else:
            _require_behavior_request_live(behavior_request)
            _announce("the published cohort is current")
            return report
    _require_behavior_request_live(behavior_request)
    return build_contracts(root, manifest, output, workers,
        **({"windows_long_paths": True} if windows_long_paths else {}),
        windows_user_link_aliases=windows_user_link_aliases,
        **({"behavior_release": behavior_release} if behavior_release is not None else {}))



def run_published_contract(
    root: Path,
    executable: Path,
    arguments: Sequence[str | Path],
    timeout: int,
    expected_report: dict[str, object] | None = None,
) -> subprocess.CompletedProcess[str]:
    root = root.resolve()
    executable = executable.resolve()
    if not (root / "toolchain").is_dir():
        raise ContractError(f"source root has no toolchain: {root}")
    if executable.name not in _expected_artifact_names():
        raise ContractError(
            "requested executable is not a published cohort artifact"
        )
    cohort = executable.parent
    report = verify_publication(cohort)
    if expected_report is not None and report != expected_report:
        raise ContractError(
            "published contract cohort changed before execution"
        )
    verify_publication_inputs(root, report)
    try:
        with tempfile.TemporaryDirectory(
            prefix=f".{cohort.name}-run-", dir=cohort.parent
        ) as temporary:
            frozen = Path(temporary)
            for path in cohort.iterdir():
                if path.is_symlink() or not path.is_file():
                    raise ContractError(
                        "published contract cohort changed while freezing"
                    )
                shutil.copyfile(path, frozen / path.name)
            frozen_report = verify_publication(frozen)
            if frozen_report != report:
                raise ContractError(
                    "published contract cohort changed while freezing"
                )
            result = ToolRunner(root / "toolchain").run(
                frozen / executable.name, arguments, timeout
            )
    except (OSError, subprocess.TimeoutExpired, BootstrapError) as error:
        raise ContractError(
            f"published contract could not run: {error}"
        ) from error
    try:
        live_report = verify_publication(cohort)
        if live_report != report:
            raise ContractError(
                "published contract cohort changed while contract ran"
            )
        verify_publication_inputs(root, report)
    except ContractError as error:
        raise ContractError(
            "published contract cohort changed while contract ran"
        ) from error
    return result


def _freeze_user_syscall_abi_inputs(
    root: Path,
    destination: Path,
    report: dict[str, object],
) -> None:
    root = root.resolve()
    expected = report.get("inputs")
    if not isinstance(expected, dict):
        raise ContractError("published contract input inventory differs")
    destination.mkdir(mode=0o700)
    for logical_path in USER_SYSCALL_ABI_INPUTS:
        record = expected.get(logical_path)
        if not _valid_digest_size_record(record):
            raise ContractError(
                f"published ABI input record differs: {logical_path}"
            )
        digest = record["sha256"]
        source = root.joinpath(*PurePosixPath(logical_path).parts)
        if source.is_symlink():
            raise ContractError(
                f"ABI input is a symlink: {logical_path}"
            )
        try:
            resolved = source.resolve(strict=True)
            resolved.relative_to(root)
            data = resolved.read_bytes()
        except (OSError, ValueError) as error:
            raise ContractError(
                f"ABI input is unavailable: {logical_path}"
            ) from error
        if (
            not resolved.is_file()
            or len(data) != record["size"]
            or hashlib.sha256(data).hexdigest() != digest
        ):
            raise ContractError(
                f"ABI input differs from the publication: {logical_path}"
            )
        target = destination.joinpath(*PurePosixPath(logical_path).parts)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    for logical_path in USER_SYSCALL_ABI_INPUTS:
        record = expected[logical_path]
        digest = record["sha256"]
        source = root.joinpath(*PurePosixPath(logical_path).parts)
        target = destination.joinpath(*PurePosixPath(logical_path).parts)
        if (
            source.stat().st_size != record["size"]
            or target.stat().st_size != record["size"]
            or _sha256(source) != digest
            or _sha256(target) != digest
        ):
            raise ContractError(
                "ABI inputs changed while the shared snapshot was frozen"
            )


def _is_windows_host() -> bool:
    return os.name == "nt"


def _checked_user_syscall_abi_report(
    result: subprocess.CompletedProcess[str],
    oracle_report: dict[str, object],
) -> dict[str, object]:
    if result.returncode != 0 or result.stderr:
        detail = (result.stderr or result.stdout).strip()
        suffix = f": {detail}" if detail else ""
        raise ContractError(
            "Cupid-built user syscall ABI contract failed"
            f" with status {result.returncode}{suffix}"
        )
    try:
        contract_report = json.loads(result.stdout)
    except (TypeError, json.JSONDecodeError) as error:
        raise ContractError(
            "Cupid-built user syscall ABI contract returned invalid JSON"
        ) from error
    if not isinstance(contract_report, dict):
        raise ContractError(
            "Cupid-built user syscall ABI contract returned a non-object"
        )
    if contract_report != oracle_report:
        raise ContractError(
            "Cupid-built user syscall ABI report differs from the "
            "independent oracle"
        )
    return contract_report


def _native_windows_user_abi_output_path(
    source_root: Path, output: Path
) -> str:
    try:
        relative = output.resolve().relative_to(source_root.resolve())
    except ValueError as error:
        raise ContractError(
            "native Windows user ABI output leaves its private source root"
        ) from error
    return "/" + relative.as_posix()


def _run_native_windows_seed_tool(
    seed: object,
    runner: ToolRunner,
    tool_name: str,
    arguments: Sequence[str | Path],
    label: str,
    timeout: int,
) -> None:
    try:
        tools = getattr(seed, "tools")
        executable = tools[tool_name]
        result = runner.run(executable, arguments, timeout)
        require_live_seed_inputs(seed)
    except (KeyError, TypeError, AttributeError) as error:
        raise ContractError(
            f"native Windows user ABI seed omits {tool_name}"
        ) from error
    except (BootstrapError, OSError, subprocess.TimeoutExpired) as error:
        raise ContractError(f"{label} could not run: {error}") from error
    if result.returncode != 0 or result.stdout or result.stderr:
        detail = result.stderr.strip() or result.stdout.strip()
        suffix = f": {detail}" if detail else ""
        raise ContractError(
            f"{label} failed with status {result.returncode}{suffix}"
        )


def _build_native_windows_user_abi_contract(
    source_root: Path,
    build_root: Path,
    seed: object,
    runner: ToolRunner,
    timeout: int,
) -> Path:
    if timeout <= 0:
        raise ContractError(
            "native Windows user ABI timeout must be positive"
        )
    source_root = source_root.resolve()
    build_root.mkdir(mode=0o700, parents=True)
    objects: dict[str, Path] = {}
    for name, logical_source, definitions, gnu_extensions in (
        NATIVE_WINDOWS_USER_ABI_COMPILE_PLAN
    ):
        output = build_root / f"{name}.o"
        arguments: list[str | Path] = ["--root", source_root]
        for definition in definitions:
            arguments.extend(("-D", definition))
        arguments.extend(
            (
                "-c",
                logical_source,
                "-I",
                "/toolchain",
                "--include-angle",
                "/toolchain/hosted/i386-linux/include",
            )
        )
        if gnu_extensions:
            arguments.append("--gnu")
        arguments.extend(
            (
                "-o",
                _native_windows_user_abi_output_path(
                    source_root, output
                ),
            )
        )
        _run_native_windows_seed_tool(
            seed,
            runner,
            "cupidc",
            arguments,
            f"native Windows CupidC for {logical_source}",
            timeout,
        )
        try:
            _validate_i386_relocatable(output)
        except (BootstrapError, OSError) as error:
            raise ContractError(
                f"native Windows CupidC produced an invalid object: {name}"
            ) from error
        objects[name] = output

    start = build_root / "start.o"
    _run_native_windows_seed_tool(
        seed,
        runner,
        "cupidasm",
        (
            "-f",
            "elf32",
            source_root / "toolchain/hosted/i386-windows/tool_start.asm",
            "-o",
            start,
        ),
        "native Windows CupidASM for the ABI contract startup",
        timeout,
    )
    try:
        _validate_i386_relocatable(start)
    except (BootstrapError, OSError) as error:
        raise ContractError(
            "native Windows CupidASM produced an invalid startup object"
        ) from error
    objects["start"] = start

    executable = build_root / "user-syscall-abi-contract.exe"
    link_arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    link_arguments.extend(_windows_tool_import_arguments())
    link_arguments.extend(("-o", executable))
    link_arguments.extend(
        objects[name] for name in NATIVE_WINDOWS_USER_ABI_LINK_ORDER
    )
    _run_native_windows_seed_tool(
        seed,
        runner,
        "cupidld",
        link_arguments,
        "native Windows CupidLD for the ABI contract",
        timeout,
    )
    try:
        _validate_static_i386_pe32(
            executable,
            int(EXPECTED_WINDOWS_TARGET["entry"]),
            WINDOWS_TOOL_IMPORTS,
        )
    except (BootstrapError, OSError) as error:
        raise ContractError(
            "native Windows CupidLD produced an invalid PE contract"
        ) from error
    return executable


def _run_native_windows_user_syscall_abi(
    root: Path, manifest: Path, timeout: int
) -> dict[str, object]:
    if not _is_windows_host():
        raise ContractError(
            "the native Windows user syscall ABI check requires Windows"
        )
    try:
        with tempfile.TemporaryDirectory(
            prefix="cupid-native-windows-user-abi-"
        ) as temporary:
            private = Path(temporary)
            source_root = private / "source"
            source_snapshot = _freeze_native_windows_user_abi_inputs(
                root, source_root
            )
            seed = freeze_seed_inputs(manifest, private / "seed")
            if seed.manifest.get("schema") != PROMOTED_WINDOWS_SEED_SCHEMA:
                raise ContractError(
                    "native Windows user ABI requires the checked Windows "
                    "execution seed"
                )
            runner = ToolRunner(source_root)
            executable = _build_native_windows_user_abi_contract(
                source_root,
                source_root / "build/user-syscall-abi",
                seed,
                runner,
                timeout,
            )
            result = runner.run(
                executable,
                ("check-snapshot", source_root, root),
                timeout,
            )
            try:
                oracle_report = check_syscall_abi(source_root)
            except UserSyscallAbiError as error:
                raise ContractError(
                    "independent user syscall ABI oracle failed: "
                    f"{error}"
                ) from error
            require_live_seed_inputs(seed)
            _require_native_windows_user_abi_inputs_unchanged(
                root, source_snapshot
            )
            return _checked_user_syscall_abi_report(
                result, oracle_report
            )
    except ContractError:
        raise
    except (BootstrapError, OSError, subprocess.TimeoutExpired) as error:
        raise ContractError(
            f"native Windows user syscall ABI check failed: {error}"
        ) from error


def run_user_syscall_abi(
    root: Path,
    manifest: Path,
    output: Path,
    workers: int = 2,
    timeout: int = 60,
    windows_manifest: Path | None = None,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise ContractError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise ContractError("Windows long-path selection must be Boolean")
    root = root.resolve()
    if windows_manifest is not None:
        return _run_native_windows_user_syscall_abi(
            root, windows_manifest, timeout
        )
    report = ensure_contracts(root, manifest, output, workers,
        **({"windows_long_paths": True} if windows_long_paths else {}),
        windows_user_link_aliases=windows_user_link_aliases)
    executable = output / "user-syscall-abi-contract.elf"
    with tempfile.TemporaryDirectory(
        prefix="cupid-user-syscall-abi-snapshot-"
    ) as temporary:
        snapshot = Path(temporary) / "source"
        _freeze_user_syscall_abi_inputs(root, snapshot, report)
        result = run_published_contract(
            root,
            executable,
            ("check-snapshot", snapshot, root),
            timeout,
            report,
        )
        try:
            oracle_report = check_syscall_abi(snapshot)
        except UserSyscallAbiError as error:
            raise ContractError(
                f"independent user syscall ABI oracle failed: {error}"
            ) from error
    contract_report = _checked_user_syscall_abi_report(
        result, oracle_report
    )
    try:
        if verify_publication(output) != report:
            raise ContractError("published contract cohort changed")
        verify_publication_inputs(root, report)
    except ContractError as error:
        raise ContractError(
            "published contract cohort changed while the ABI check ran"
        ) from error
    return contract_report


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Build and run Cupid-owned toolchain contracts."
    )
    subparsers = parser.add_subparsers(dest="command", required=True)
    build = subparsers.add_parser(
        "build", help="build the complete checked contract cohort"
    )
    build.add_argument("--root", required=True, type=Path)
    build.add_argument("--manifest", required=True, type=Path)
    build.add_argument("--behavior-release", type=Path,
                       help="reuse an explicitly reviewed, byte-identical seed cohort for behavior")
    build.add_argument("--compare-oracle", action="store_true",
                       help="also compare the SDK stages and manifest independently in Python")
    build.add_argument("--output", required=True, type=Path)
    build.add_argument("--workers", type=int, default=2)
    build.add_argument("--windows-long-paths", action="store_true")
    build.add_argument("--windows-user-link-aliases", action=argparse.BooleanOptionalAction, default=True)
    ensure = subparsers.add_parser(
        "ensure", help="build the checked cohort when it is not current"
    )
    ensure.add_argument("--root", required=True, type=Path)
    ensure.add_argument("--manifest", required=True, type=Path)
    ensure.add_argument("--behavior-release", type=Path,
                        help="reuse an explicitly reviewed, byte-identical seed cohort for behavior")
    ensure.add_argument("--output", required=True, type=Path)
    ensure.add_argument("--workers", type=int, default=2)
    ensure.add_argument("--windows-long-paths", action="store_true")
    ensure.add_argument("--windows-user-link-aliases", action=argparse.BooleanOptionalAction, default=True)
    user_abi = subparsers.add_parser(
        "user-abi", help="check the user syscall ABI with the Cupid contract"
    )
    user_abi.add_argument("--root", required=True, type=Path)
    user_abi.add_argument("--manifest", required=True, type=Path)
    user_abi.add_argument("--windows-manifest", type=Path)
    user_abi.add_argument("--output", required=True, type=Path)
    user_abi.add_argument("--workers", type=int, default=2)
    user_abi.add_argument("--timeout", type=int, default=60)
    user_abi.add_argument("--windows-long-paths", action="store_true")
    user_abi.add_argument("--windows-user-link-aliases", action=argparse.BooleanOptionalAction, default=True)
    run = subparsers.add_parser(
        "run", help="run one published static i386 contract"
    )
    run.add_argument("--root", required=True, type=Path)
    run.add_argument("--executable", required=True, type=Path)
    run.add_argument("--timeout", type=int, default=900)
    run.add_argument("arguments", nargs=argparse.REMAINDER)
    verify = subparsers.add_parser(
        "verify", help="verify one published checked contract cohort"
    )
    verify.add_argument("--root", required=True, type=Path)
    verify.add_argument("--output", required=True, type=Path)
    subparsers.add_parser("list", help="list the owned contract names")
    return parser



def main(argv: list[str] | None = None) -> int:
    arguments = _build_parser().parse_args(argv)
    try:
        if arguments.command == "list":
            validate_plans(CONTRACT_PLANS)
            for plan in CONTRACT_PLANS:
                print(plan.name)
            return 0
        if arguments.command == "build":
            report = build_contracts(
                arguments.root,
                arguments.manifest,
                arguments.output,
                arguments.workers,
                windows_long_paths=arguments.windows_long_paths,
                windows_user_link_aliases=arguments.windows_user_link_aliases,
                compare_oracle=arguments.compare_oracle,
                **({"behavior_release": arguments.behavior_release} if arguments.behavior_release is not None else {}),
            )
            print(
                "CupidC toolchain contracts: ok "
                f"({len(report['artifacts'])} artifacts)"
            )
            return 0
        if arguments.command == "ensure":
            report = ensure_contracts(
                arguments.root,
                arguments.manifest,
                arguments.output,
                arguments.workers,
                windows_long_paths=arguments.windows_long_paths,
                windows_user_link_aliases=arguments.windows_user_link_aliases,
                **({"behavior_release": arguments.behavior_release} if arguments.behavior_release is not None else {}),
            )
            print(
                "CupidC toolchain contracts: ready "
                f"({len(report['artifacts'])} artifacts)"
            )
            return 0
        if arguments.command == "user-abi":
            report = run_user_syscall_abi(
                arguments.root,
                arguments.manifest,
                arguments.output,
                arguments.workers,
                arguments.timeout,
                arguments.windows_manifest,
                windows_long_paths=arguments.windows_long_paths,
                windows_user_link_aliases=arguments.windows_user_link_aliases,
            )
            print(json.dumps(report, sort_keys=True))
            return 0
        if arguments.command == "verify":
            report = verify_publication(arguments.output)
            verify_publication_inputs(arguments.root, report)
            print(
                "CupidC toolchain contracts: verified "
                f"({len(report['artifacts'])} artifacts)"
            )
            return 0
        tool_arguments = list(arguments.arguments)
        if tool_arguments[:1] == ["--"]:
            tool_arguments = tool_arguments[1:]
        result = run_published_contract(
            arguments.root,
            arguments.executable,
            tool_arguments,
            arguments.timeout,
        )
        sys.stdout.write(result.stdout or "")
        sys.stderr.write(result.stderr or "")
        return result.returncode
    except (BootstrapError, ContractError, OSError) as error:
        print(f"CupidC toolchain contracts failed: {error}", file=sys.stderr)
        return 1



if __name__ == "__main__":
    raise SystemExit(main())
