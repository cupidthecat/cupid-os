#!/usr/bin/env python3
## @file bootstrap_toolchain.py
#  @brief Verify seed tools and use them to rebuild the Cupid Toolchain.

"""Verify and consume the checked Cupid Toolchain bootstrap seed."""

from __future__ import annotations

import argparse
import errno
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from copy import deepcopy
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Mapping, Sequence

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

if __name__ == "__main__":
    # The release coordinator imports this module by its package name. Keep
    # its BootstrapError identical to the one handled by the CLI below.
    sys.modules["tools.bootstrap_toolchain"] = sys.modules[__name__]


SEED_SCHEMA = "cupid.bootstrap-seed.v1"
WINDOWS_SEED_SCHEMA = "cupid.execution-seed.v1"
PROMOTED_SEED_SCHEMA = "cupid.bootstrap-seed.v2"
PROMOTED_WINDOWS_SEED_SCHEMA = "cupid.execution-seed.v2"
SEED_SOURCE_REVISION = "a17c9465911da41d59b7ada71733d36c39faa5ea"
SEED_SOURCE_INPUT_COUNT = 50
SEED_SOURCE_SNAPSHOT_SHA256 = (
    "46c5335c80d822dd5085ee22077486ea647e5396482d42454847c87e4222aa67"
)
TOOL_NAMES = ("cupidasm", "cupiddis", "cupidld", "cupidobj", "cupidc")
CANDIDATE_TOOL_NAMES = (*TOOL_NAMES, "cupidbuild")
TOOL_DISPLAY_NAMES = {
    "cupidasm": "CupidASM",
    "cupiddis": "CupidDis",
    "cupidld": "CupidLD",
    "cupidobj": "CupidObj",
    "cupidc": "CupidC",
    "cupidbuild": "CupidBuild",
}
PRODUCER_NAMES = ("cupidc", "cupidasm", "cupidld")
EXPECTED_TARGET = {
    "abi": "linux-int80",
    "architecture": "i386",
    "byte_order": "little",
    "elf_class": 32,
    "entry": 0x08048000,
    "linkage": "static",
    "operating_system": "linux",
}
EXPECTED_WINDOWS_TARGET = {
    "abi": "windows-stdcall-imports",
    "architecture": "i386",
    "byte_order": "little",
    "entry": 0x00401000,
    "linkage": "kernel32-imports",
    "operating_system": "windows",
    "pe_class": 32,
}

PRIVATE_TOOL_CLEANUP_RETRIES = 40
PRIVATE_TOOL_CLEANUP_DELAY_SECONDS = 0.05


def _remove_private_tool_directory(directory: Path) -> None:
    """Remove a staged native tool after transient Windows locks clear."""
    for attempt in range(PRIVATE_TOOL_CLEANUP_RETRIES + 1):
        try:
            shutil.rmtree(directory)
        except OSError as error:
            if (
                getattr(error, "winerror", None) != 32
                or attempt >= PRIVATE_TOOL_CLEANUP_RETRIES
            ):
                raise
            time.sleep(PRIVATE_TOOL_CLEANUP_DELAY_SECONDS)
        else:
            return


EXPECTED_PRODUCER_LINEAGE = {
    "assembly": "stage-three CupidASM from the checked-seed bootstrap",
    "c": "stage-three CupidC from the checked-seed bootstrap",
    "link": "stage-three CupidLD from the checked-seed bootstrap",
}
EXPECTED_WINDOWS_PRODUCER_LINEAGE = {
    "assembly": (
        "native stage-three CupidASM from the checked i386 Windows bootstrap"
    ),
    "c": "native stage-three CupidC from the checked i386 Windows bootstrap",
    "link": (
        "native stage-three CupidLD from the checked i386 Windows bootstrap"
    ),
}
WINDOWS_SEED_SOURCE_REVISION = (
    "a17c9465911da41d59b7ada71733d36c39faa5ea"
)
WINDOWS_SEED_SOURCE_SNAPSHOT_SHA256 = (
    "46c5335c80d822dd5085ee22077486ea647e5396482d42454847c87e4222aa67"
)
WINDOWS_SEED_PARENT_MANIFEST_SHA256 = (
    "b6e34a2e18dd18aba91c6358116eafde39953566efeadb224575ac8c13ab2c1b"
)
WINDOWS_SEED_PARENT_SOURCE_REVISION = (
    "a17c9465911da41d59b7ada71733d36c39faa5ea"
)
PROMOTION_PARENT_LINUX_MANIFEST_SHA256 = '60d7070d2c6d1c39d90f06bf9849f4effc3143dfccb16e3f4b4719e78c39af02'
PROMOTION_PARENT_WINDOWS_MANIFEST_SHA256 = '83c61333ab70505b4049571975f8887408e356232ff56169c0eab755d5d906bf'
PROMOTION_PARENT_SOURCE_REVISION = '1a84cc03b6181a49568d5d35a11ec10374ef7464'
PROMOTED_SOURCE_INPUT_COUNT = 144
PROMOTED_SOURCE_REVISION = '22ff38cdd1be86149c8d97d4e329513395a0a51f'
PROMOTED_SOURCE_SNAPSHOT_SHA256 = '083b62d1a44a311481ff115d0d766e63aa9018e75b8f05d71f9f8d6d26335350'
PROMOTED_LINUX_MANIFEST_SHA256 = '5cee84ede5bdc48798f0fa8c38e8919df32729ed1f2b9c01abcf4d7a30af3449'
PROMOTED_WINDOWS_MANIFEST_SHA256 = '4042e1b6cdf23544fb66c3b36b5f739fa450b39bc1c836a640f957108000ff80'
PROMOTED_LINUX_ARTIFACT_IDENTITIES = {'cupidasm': (481472, '45425d1e4986512d4634299dc98ea3e0d06453e97762055de841ce9f3f60f14b'), 'cupiddis': (510776, 'd10facf9fa3e13695651564f40dce3aa66d4a3edc40e949c9788b80cd7cab158'), 'cupidld': (289212, '3626e53339a3d0d7edd2f3cf614906cd6e6056b20b790d6aabfb08d8e700450b'), 'cupidobj': (390092, '0897a683ae0eeddbde0d2f8a40a362dff074d9915261b94e5af113ac30c41d1f'), 'cupidc': (2488496, '11ccbbe2f58ef59cd2b8690c11963f133ed9fb4ba06222fa0a0287d46bdc04f1'), 'cupidbuild': (1447244, 'e83dbee1f5a8da7bda89b004a7a07c78d738cbf7950d04ac96888c39555e1c79')}
PROMOTED_WINDOWS_ARTIFACT_IDENTITIES = {'cupidasm': (476672, '6af53871cebe63548d1f16e53659f5dfa674bc0f6fb2ddbde18c8ced38b448bb'), 'cupiddis': (505856, 'f3f6172b83e8d66ef57975e3e790113ca39571203eac02c238da53c2590d52d3'), 'cupidld': (291328, '3c2a98dcaee1baba8044474cf9af99da52a32779d8b59668727df1a0408a62d6'), 'cupidobj': (386048, 'f52a350091ed592600dc4e60f5bad05bbed3c35a2f3d9edbd79b3396e96f1fea'), 'cupidc': (2432512, '9a719ab13d96a4182470ce3ab31036c2e9b9a3459935c7e42f07830151178db1'), 'cupidbuild': (1430016, 'b0144d227ffa33773851bc033bc0305294d7e6f2b0351b0d45933921887f82ce')}
PROMOTED_LINUX_PLAN_SHA256 = 'f2b49c96aaa306f7e77701d504f0ae39fb67e830d99d0b4cfbd4678295f6e1be'
PROMOTED_WINDOWS_PLAN_SHA256 = '2b2396821d32fb8eb69d3a3765a943a7825b16ea06732c0ae7a2eff06d4b4be2'
WINDOWS_TOOL_SEED_IMPORTS = (
    (
        "KERNEL32.dll",
        (
            "CloseHandle",
            "CreateFileA",
            "ExitProcess",
            "GetCommandLineA",
            "GetCurrentDirectoryA",
            "GetLastError",
            "GetStdHandle",
            "ReadFile",
            "SetFilePointer",
            "VirtualAlloc",
            "VirtualFree",
            "WriteFile",
        ),
    ),
)
WINDOWS_TOOL_IMPORTS = (
    (
        "KERNEL32.dll",
        (
            "CloseHandle",
            "CreateFileA",
            "ExitProcess",
            "GetCommandLineA",
            "GetCurrentDirectoryA",
            "GetFileInformationByHandle",
            "GetLastError",
            "GetStdHandle",
            "ReadFile",
            "SetFilePointer",
            "VirtualAlloc",
            "VirtualFree",
            "WriteFile",
        ),
    ),
)
WINDOWS_LINKER_SEED_IMPORTS = (
    (
        "KERNEL32.dll",
        (
            "CloseHandle",
            "CreateFileA",
            "DeleteFileA",
            "ExitProcess",
            "FlushFileBuffers",
            "GetCommandLineA",
            "GetCurrentDirectoryA",
            "GetFullPathNameA",
            "GetLastError",
            "GetStdHandle",
            "MoveFileExA",
            "ReadFile",
            "SetFilePointer",
            "VirtualAlloc",
            "VirtualFree",
            "WriteFile",
        ),
    ),
)
WINDOWS_LINKER_IMPORTS = (
    (
        "KERNEL32.dll",
        (
            "CloseHandle",
            "CreateFileA",
            "DeleteFileA",
            "ExitProcess",
            "FlushFileBuffers",
            "GetCommandLineA",
            "GetCurrentDirectoryA",
            "GetFileInformationByHandle",
            "GetFullPathNameA",
            "GetLastError",
            "GetStdHandle",
            "MoveFileExA",
            "ReadFile",
            "SetFilePointer",
            "VirtualAlloc",
            "VirtualFree",
            "WriteFile",
        ),
    ),
)
WINDOWS_CUPIDBUILD_SEED_KERNEL32_IMPORTS = (
    "CloseHandle",
    "CreateDirectoryA",
    "CreateFileA",
    "CreateProcessA",
    "DeleteFileA",
    "ExitProcess",
    "FindClose",
    "FindFirstFileA",
    "FindNextFileA",
    "FlushFileBuffers",
    "GetCommandLineA",
    "GetCurrentDirectoryA",
    "GetCurrentProcessId",
    "GetExitCodeProcess",
    "GetFileAttributesA",
    "GetFileInformationByHandle",
    "GetFullPathNameA",
    "GetLastError",
    "GetStdHandle",
    "MoveFileExA",
    "OpenProcess",
    "ReadFile",
    "RemoveDirectoryA",
    "SetFilePointer",
    "TerminateProcess",
    "VirtualAlloc",
    "VirtualFree",
    "WaitForSingleObject",
    "WriteFile",
)
WINDOWS_CUPIDBUILD_KERNEL32_IMPORTS = (
    "CloseHandle",
    "CreateDirectoryA",
    "CreateFileA",
    "CreateProcessA",
    "DeleteFileA",
    "DeleteProcThreadAttributeList",
    "ExitProcess",
    "FindClose",
    "FindFirstFileA",
    "FindNextFileA",
    "FlushFileBuffers",
    "GetCommandLineA",
    "GetCurrentDirectoryA",
    "GetCurrentProcessId",
    "GetExitCodeProcess",
    "GetFileAttributesA",
    "GetFileInformationByHandle",
    "GetFullPathNameA",
    "GetLastError",
    "GetStdHandle",
    "InitializeProcThreadAttributeList",
    "MoveFileExA",
    "OpenProcess",
    "ReadFile",
    "RemoveDirectoryA",
    "SetFilePointer",
    "SetHandleInformation",
    "TerminateProcess",
    "UpdateProcThreadAttribute",
    "VirtualAlloc",
    "VirtualFree",
    "WaitForSingleObject",
    "WriteFile",
)
WINDOWS_CUPIDBUILD_IMPORTS = (
    (
        "KERNEL32.dll",
        WINDOWS_CUPIDBUILD_KERNEL32_IMPORTS,
    ),
    (
        "NTDLL.dll",
        ("NtCreateFile", "NtQueryDirectoryFile", "NtSetInformationFile"),
    ),
)
WINDOWS_CUPIDBUILD_SEED_IMPORTS = (
    ("KERNEL32.dll", WINDOWS_CUPIDBUILD_SEED_KERNEL32_IMPORTS),
    ("NTDLL.dll", ("NtSetInformationFile",)),
)
WINDOWS_CUPIDBUILD_IMPORT_PROFILES = (
    WINDOWS_CUPIDBUILD_SEED_IMPORTS,
    WINDOWS_CUPIDBUILD_IMPORTS,
)
EXPECTED_LINUX_FIXED_POINT_COMMAND = "make bootstrap-from-seed"
EXPECTED_WINDOWS_FIXED_POINT_COMMAND = "make bootstrap-windows-from-seed"
EXPECTED_INCLUDE_ARGUMENTS = (
    "-I",
    "/toolchain",
    "--include-angle",
    "/toolchain/hosted/i386-linux/include",
)
EXPECTED_STARTUP = "/toolchain/hosted/i386-linux/start.asm"
CUPIDOBJ_FRAGMENTS = (
    "toolchain/cupidobj_install_sources.inc",
    "toolchain/cupidobj_iso.inc",
    "toolchain/cupidobj_profile_manifest.inc",
)
CUPIDBUILD_CORE_FRAGMENTS = (
    "toolchain/cupidbuild_compile_inputs.inc",
    "toolchain/cupidbuild_compile_profile.inc",
    "toolchain/cupidbuild_disk_image.inc",
    "toolchain/cupidbuild_kernel_image.inc",
    "toolchain/cupidbuild_validation.inc",
)
CUPIDBUILD_HOST_FRAGMENTS = (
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
)
EXPECTED_SOURCES = (
    ("runtime", "/toolchain/hosted/i386-linux/runtime.cc", True),
    ("ctool", "/toolchain/ctool.cc", False),
    ("ctool_host", "/toolchain/ctool_host.cc", False),
    ("elf32", "/toolchain/elf32.cc", False),
    ("x86", "/toolchain/x86.cc", False),
    ("cupidasm", "/toolchain/cupidasm.cc", False),
    ("cupidasm_main", "/toolchain/cupidasm_main.cc", False),
    ("cupiddis", "/toolchain/cupiddis.cc", False),
    ("cupiddis_main", "/toolchain/cupiddis_main.cc", False),
    ("cupidobj", "/toolchain/cupidobj.cc", False),
    ("cupidobj_main", "/toolchain/cupidobj_main.cc", False),
    ("cupidld", "/toolchain/cupidld.cc", False),
    ("cupidld_main", "/toolchain/cupidld_main.cc", False),
    ("cupidc_pp", "/toolchain/cupidc_pp.cc", False),
    ("cupidc_type", "/toolchain/cupidc_type.cc", False),
    ("cupidc_frontend", "/toolchain/cupidc_frontend.cc", False),
    ("cupidc_ir", "/toolchain/cupidc_ir.cc", False),
    ("cupidc_emit", "/toolchain/cupidc_emit.cc", False),
    ("cupidc_main", "/toolchain/cupidc_main.cc", False),
)
EXPECTED_LINKS = {
    "cupidasm": (
        "start",
        "cupidasm_main",
        "cupidasm",
        "ctool_host",
        "ctool",
        "elf32",
        "x86",
        "runtime",
    ),
    "cupiddis": (
        "start",
        "cupiddis_main",
        "cupiddis",
        "ctool_host",
        "ctool",
        "elf32",
        "x86",
        "runtime",
    ),
    "cupidld": (
        "start",
        "cupidld_main",
        "cupidld",
        "ctool_host",
        "ctool",
        "elf32",
        "runtime",
    ),
    "cupidobj": (
        "start",
        "cupidobj_main",
        "cupidobj",
        "ctool_host",
        "ctool",
        "elf32",
        "runtime",
    ),
    "cupidc": (
        "start",
        "cupidc_main",
        "cupidc_emit",
        "cupidc_ir",
        "cupidc_frontend",
        "cupidc_type",
        "cupidc_pp",
        "ctool_host",
        "ctool",
        "elf32",
        "x86",
        "runtime",
    ),
}
EARLIER_PROMOTED_SOURCES = (
    ('cupidbuild', '/toolchain/cupidbuild.cc', False),
    ('cupidbuild_host', '/toolchain/cupidbuild_host.cc', False),
    ('cupidbuild_main', '/toolchain/cupidbuild_main.cc', False),
    ('seed_manifest', '/toolchain/seed_manifest.cc', False),
    ('seed_release', '/toolchain/seed_release.cc', False),
    ('contract_parse_internal', '/toolchain/contract_parse_internal.cc', False),
    ('cupidbuild_artifacts', '/toolchain/cupidbuild_artifacts.cc', False),
    ('artifact_size_policy', '/toolchain/artifact_size_policy.cc', False),
)
EARLIER_PROMOTED_CUPIDBUILD_LINK = (
    'start',
    'cupidbuild_main',
    'cupidbuild',
    'cupidbuild_host',
    'ctool_host',
    'ctool',
    'elf32',
    'seed_manifest',
    'seed_release',
    'contract_parse_internal',
    'cupidbuild_artifacts',
    'artifact_size_policy',
    'runtime',
)
ISO_PUBLICATION_SOURCES = (
    ("cupidbuild", "/toolchain/cupidbuild.cc", False),
    ("cupidbuild_host", "/toolchain/cupidbuild_host.cc", False),
    ("cupidbuild_main", "/toolchain/cupidbuild_main.cc", False),
    ("seed_manifest", "/toolchain/seed_manifest.cc", False),
    ("seed_release", "/toolchain/seed_release.cc", False),
    ("contract_parse_internal", "/toolchain/contract_parse_internal.cc", False),
    ("cupidbuild_artifacts", "/toolchain/cupidbuild_artifacts.cc", False),
    ("artifact_size_policy", "/toolchain/artifact_size_policy.cc", False),
    ("user_syscall_abi", "/toolchain/user_syscall_abi.cc", False),
    ("cupidbuild_user_abi", "/toolchain/cupidbuild_user_abi.cc", False),
    ("iso_fixture_bundle", "/toolchain/iso_fixture_bundle.cc", False),
    ("cupidbuild_iso", "/toolchain/cupidbuild_iso.cc", False),
    ("cupidbuild_iso_capture", "/toolchain/cupidbuild_iso_capture.cc", False),
    ("cupidbuild_iso_image", "/toolchain/cupidbuild_iso_image.cc", False),
    ("cupidbuild_iso_publication", "/toolchain/cupidbuild_iso_publication.cc", False),
)
DISK_FOUNDATION_SOURCES = (
    ("fat16_stage", "/toolchain/fat16_stage.cc", False),
    ("fat16_names", "/toolchain/fat16_names.cc", False),
    ("disk_image", "/toolchain/disk_image.cc", False),
)
PROMOTED_SOURCES = (*ISO_PUBLICATION_SOURCES, *DISK_FOUNDATION_SOURCES)
SOURCE_OWNER_SOURCES = (
    ("cupidbuild_source_path", "/toolchain/cupidbuild_source_path.cc", False),
    ("cupidbuild_source_file", "/toolchain/cupidbuild_source_file.cc", False),
    ("cupidbuild_source_stage", "/toolchain/cupidbuild_source_stage.cc", False),
    ("cupidbuild_disk_integer", "/toolchain/cupidbuild_disk_integer.cc", False),
    ("cupidbuild_disk_options", "/toolchain/cupidbuild_disk_options.cc", False),
    ("cupidbuild_disk_input_discovery", "/toolchain/cupidbuild_disk_input_discovery.cc", False),
    ("path_encoding", "/toolchain/path_encoding.cc", False),
)
CANDIDATE_SOURCES = (*PROMOTED_SOURCES, *SOURCE_OWNER_SOURCES)
CUPIDBUILD_SDK_SOURCE_NAME = "cupidbuild_sdk_manifest"
CUPIDBUILD_SDK_SOURCE_PATH = "/toolchain/tests/toolchain_manifest_contract.cc"
CUPIDBUILD_SDK_LINUX_PLAN_SHA256 = "f2b49c96aaa306f7e77701d504f0ae39fb67e830d99d0b4cfbd4678295f6e1be"
CANDIDATE_CUPIDOBJ_LINK = (
    "start", "cupidobj_main", "cupidobj", "iso_fixture_bundle",
    "ctool_host", "ctool", "elf32", "runtime",
)
ISO_BUNDLE_CUPIDBUILD_LINK = (
    "start",
    "cupidbuild_main",
    "cupidbuild",
    "cupidbuild_host",
    "ctool_host",
    "ctool",
    "elf32",
    "seed_manifest",
    "seed_release",
    "contract_parse_internal",
    "cupidbuild_artifacts",
    "artifact_size_policy",
    "user_syscall_abi",
    "cupidbuild_user_abi",
    "runtime",
)
ISO_PUBLICATION_CUPIDBUILD_LINK = (
    "start", "cupidbuild_main", "cupidbuild", "cupidbuild_host",
    "ctool_host", "ctool", "elf32", "seed_manifest", "seed_release",
    "contract_parse_internal", "cupidbuild_artifacts", "artifact_size_policy",
    "user_syscall_abi", "cupidbuild_user_abi", "iso_fixture_bundle",
    "cupidbuild_iso", "cupidbuild_iso_capture", "cupidbuild_iso_image",
    "cupidbuild_iso_publication", "runtime",
)
PROMOTED_CUPIDBUILD_LINK = (
    *ISO_PUBLICATION_CUPIDBUILD_LINK[:-1],
    "fat16_stage", "fat16_names", "disk_image", "runtime",
)
CANDIDATE_CUPIDBUILD_LINK = (
    *PROMOTED_CUPIDBUILD_LINK[:-1],
    "cupidbuild_source_path", "cupidbuild_source_file", "cupidbuild_source_stage",
    "cupidbuild_disk_integer", "cupidbuild_disk_options", "cupidbuild_disk_input_discovery",
    "path_encoding",
    "runtime",
)
PROMOTED_CUPIDOBJ_LINK = CANDIDATE_CUPIDOBJ_LINK
REPORT_SCHEMA = "cupid.bootstrap-report.v1"
WINDOWS_REPORT_SCHEMA = "cupid.windows-bootstrap-report.v1"
BOOTSTRAP_PUBLICATION_NAMES = (
    "stage-two",
    "stage-three",
    "stage-four",
    "behavior",
    "bootstrap-report.json",
)
WINDOWS_COMPILE_DEFINES = frozenset(
    {
        "ctool_host",
        "cupidasm_main",
        "cupidc_main",
        "cupiddis_main",
        "cupidld_main",
        "cupidobj_main",
        "cupidbuild",
        "cupidbuild_host",
        "publication_runtime",
    }
)
WSL_PRIVATE_RUN_SCRIPT = (
    "umask 077; "
    'private="$(mktemp -d '
    '"${TMPDIR:-/tmp}/cupid-bootstrap-tool.XXXXXX")" || exit 125; '
    'chmod 700 "$private" || exit 125; '
    'probe="$private/tool"; '
    "trap 'rm -rf -- \"$private\"' EXIT HUP INT TERM; "
    'cd "$1" || exit 125; '
    'cp "$2" "$probe" || exit 125; '
    'chmod 700 "$probe" || exit 125; '
    'shift 2; "$probe" "$@"'
)

WSL_PATH_BATCH_SCRIPT = r"""for source do
    if ! translated=$(wslpath -a "$source") || [ -z "$translated" ]; then
        printf 'WSL could not translate %s\n' "$source" >&2
        exit 1
    fi
    printf '%s\000' "$translated"
done"""


@dataclass(frozen=True)
class Stage:
    objects: dict[str, Path]
    tools: dict[str, Path]


@dataclass(frozen=True)
class SeedInputs:
    manifest: dict[str, object]
    manifest_bytes: bytes
    manifest_sha256: str
    live_manifest_path: Path
    artifact_bytes: tuple[tuple[str, bytes], ...]
    tools: dict[str, Path]
    behavior_release: object | None = None


@dataclass(frozen=True)
class SourceInputs:
    root: Path
    inventory: dict[str, dict[str, object]]
    windows_utf8: bool = False
    windows_long_paths: bool = False
    windows_user_link_aliases: bool = False
    windows_observer_workers: bool = False


@dataclass(frozen=True)
class WindowsPlanProfile:
    utf8: bool
    long_paths: bool
    user_link_aliases: bool
    observer_workers: bool
    generation_scheduler: bool = False


def _windows_generation_enabled(plan, utf8, long_paths, user_link_aliases, observer_workers):
    return (utf8 and long_paths and user_link_aliases and observer_workers
            and CUPIDBUILD_SDK_SOURCE_NAME in plan["links"].get("cupidbuild", ()))


class ToolRunner:
    """Run checked i386 tools through their native host boundary."""

    def __init__(self, working_directory: Path):
        self.working_directory = working_directory.resolve()
        self.uses_wsl = os.name == "nt"

    @property
    def platform_name(self) -> str:
        return "windows-wsl" if self.uses_wsl else "linux"

    @staticmethod
    def _wsl_command() -> str:
        if os.name == "nt":
            system_root = os.environ.get("SystemRoot")
            if system_root:
                executable_path = Path(system_root) / "System32" / "wsl.exe"
                if executable_path.is_file():
                    return str(executable_path)
        else:
            executable = shutil.which("wsl")
            if executable is not None:
                return executable
        raise BootstrapError(
            "WSL is required to run the i386 Linux seed on Windows"
        )

    def _wsl_path(self, path: Path) -> str:
        result = subprocess.run(
            [
                self._wsl_command(),
                "-e",
                "wslpath",
                "-a",
                str(path.resolve()),
            ],
            text=True,
            encoding="utf-8",
            capture_output=True,
        )
        if result.returncode != 0 or not result.stdout.strip():
            raise BootstrapError(
                f"WSL could not translate {path}: {result.stderr.strip()}"
            )
        return result.stdout.strip()

    @staticmethod
    def _wsl_host_path(argument: str | Path) -> Path | None:
        if isinstance(argument, Path):
            return argument
        if re.match(r"^[A-Za-z]:[\\/]", argument):
            return Path(argument)
        return None

    def _wsl_argument(self, argument: str | Path) -> str:
        path = self._wsl_host_path(argument)
        return self._wsl_path(path) if path is not None else str(argument)

    def _wsl_invocation(
        self, executable: Path, arguments: Sequence[str | Path], timeout: int,
    ) -> tuple[str, str, list[str]]:
        invocation = (self.working_directory, executable, *arguments)
        host_paths = [self._wsl_host_path(argument) for argument in invocation]
        resolved = [path.resolve() if path is not None else None for path in host_paths]
        unique = tuple(dict.fromkeys(path for path in resolved if path is not None))
        command = [self._wsl_command(), "-e", "sh", "-c", WSL_PATH_BATCH_SCRIPT,
                   "sh", *(str(path) for path in unique)]
        result = subprocess.run(command, encoding="utf-8", capture_output=True, timeout=timeout)
        if result.returncode != 0 and not result.stdout and not result.stderr:
            result = subprocess.run(command, encoding="utf-8", capture_output=True, timeout=timeout)
        if result.returncode != 0:
            detail = result.stderr.strip() or f"wsl.exe exited with status {result.returncode}"
            raise BootstrapError(f"WSL could not translate checked tool paths: {detail}")
        translated = result.stdout.split("\0")
        if (len(translated) != len(unique) + 1 or translated[-1] != "" or
                any(not path.startswith("/") for path in translated[:-1])):
            raise BootstrapError("WSL returned an incomplete checked tool path list")
        linux_paths = dict(zip(unique, translated[:-1], strict=True))
        working_directory, tool, *linux_arguments = [
            linux_paths[path] if path is not None else str(argument)
            for argument, path in zip(invocation, resolved)
        ]
        return working_directory, tool, linux_arguments

    @staticmethod
    def _read_executable_signature(executable: Path) -> bytes:
        try:
            with executable.open("rb") as source:
                return source.read(4)
        except OSError as error:
            raise BootstrapError(
                f"cannot read checked tool {executable}: {error}"
            ) from error

    def display_argument(
        self, executable: Path, argument: str | Path
    ) -> str:
        """Render an argument as the selected tool receives it."""
        signature = self._read_executable_signature(executable)
        if os.name == "nt" and signature == b"\x7fELF":
            return self._wsl_argument(argument)
        return str(argument)

    def run(
        self,
        executable: Path,
        arguments: Sequence[str | Path],
        timeout: int,
    ) -> subprocess.CompletedProcess[str]:
        signature = self._read_executable_signature(executable)
        is_linux_elf = signature == b"\x7fELF"
        is_windows_pe = signature[:2] == b"MZ"
        if not is_linux_elf and not is_windows_pe:
            raise BootstrapError(
                f"checked tool has an unsupported executable format: "
                f"{executable.name}"
            )
        if os.name != "nt" and is_windows_pe:
            raise BootstrapError(
                "the i386 Windows seed requires a Windows host"
            )
        if os.name == "nt" and is_linux_elf:
            wsl_command = self._wsl_command()
            linux_working_directory, linux_executable, linux_arguments = self._wsl_invocation(
                executable, arguments, timeout,
            )
            return subprocess.run(
                [
                    wsl_command,
                    "-e",
                    "sh",
                    "-c",
                    WSL_PRIVATE_RUN_SCRIPT,
                    "sh",
                    linux_working_directory,
                    linux_executable,
                    *linux_arguments,
                ],
                text=True,
                capture_output=True,
                timeout=timeout,
            )

        temporary = Path(tempfile.mkdtemp(prefix="cupid-bootstrap-tool-"))
        native_image_ran = False
        operation_error: BaseException | None = None
        try:
            staged_executable = temporary / executable.name
            shutil.copyfile(executable, staged_executable)
            staged_executable.chmod(0o700)
            command = [str(staged_executable), *map(str, arguments)]
            deadline = time.monotonic() + timeout
            remaining = timeout
            busy_delays = iter((0.01, 0.03, 0.06))
            while True:
                try:
                    result = subprocess.run(
                        command,
                        cwd=self.working_directory,
                        text=True,
                        capture_output=True,
                        timeout=remaining,
                    )
                except subprocess.TimeoutExpired:
                    native_image_ran = True
                    raise
                except OSError as error:
                    # An executable reported as busy has not started. Retry
                    # the same private copy within the original launch budget.
                    delay = next(busy_delays, None)
                    if (error.errno != errno.ETXTBSY or delay is None or
                            time.monotonic() + delay >= deadline):
                        raise
                    time.sleep(delay)
                    remaining = deadline - time.monotonic()
                    if remaining <= 0.0:
                        raise
                else:
                    native_image_ran = True
                    return result
        except BaseException as error:
            operation_error = error
            raise
        finally:
            try:
                if native_image_ran:
                    _remove_private_tool_directory(temporary)
                else:
                    shutil.rmtree(temporary)
            except OSError as cleanup_error:
                if operation_error is None:
                    raise
                if hasattr(operation_error, "add_note"):
                    operation_error.add_note(
                        f"private checked-tool cleanup also failed: {cleanup_error}"
                    )



class BootstrapError(RuntimeError):
    """A checked bootstrap input or operation failed validation."""


def _require_object(value: object, label: str) -> dict[str, object]:
    if not isinstance(value, dict):
        raise BootstrapError(f"{label} must be an object")
    return value


def _require_list(value: object, label: str) -> list[object]:
    if not isinstance(value, list):
        raise BootstrapError(f"{label} must be an array")
    return value


def _require_exact_keys(
    value: dict[str, object],
    expected: set[str] | frozenset[str],
    label: str,
) -> None:
    if set(value) != set(expected):
        raise BootstrapError(f"{label} keys differ")


def _require_lower_hex(value: object, size: int, label: str) -> str:
    if (
        not isinstance(value, str)
        or re.fullmatch(rf"[0-9a-f]{{{size}}}", value) is None
    ):
        raise BootstrapError(f"{label} is invalid")
    return value


def _manifest_object(
    pairs: list[tuple[str, object]],
) -> dict[str, object]:
    value: dict[str, object] = {}
    for key, item in pairs:
        if key in value:
            raise BootstrapError(
                f"manifest contains duplicate JSON key: {key}"
            )
        value[key] = item
    return value


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        while True:
            chunk = source.read(1024 * 1024)
            if not chunk:
                break
            digest.update(chunk)
    return digest.hexdigest()


def _build_plan_sha256(plan: dict[str, object]) -> str:
    encoded = json.dumps(
        plan, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")
    return hashlib.sha256(encoded).hexdigest()


def _candidate_build_plan(
    checked_plan: dict[str, object], *, include_sdk_verifier: bool = False,
) -> dict[str, object]:
    """Return a defensive six-tool plan, upgrading a v1 plan if needed."""
    if type(include_sdk_verifier) is not bool:
        raise BootstrapError("SDK verifier selection must be Boolean")
    raw_sources = _require_list(
        checked_plan.get("sources"), "build_plan.sources"
    )
    sources = [
        dict(_require_object(source, "build source"))
        for source in raw_sources
    ]
    sdk_source = {
        "name": CUPIDBUILD_SDK_SOURCE_NAME,
        "path": CUPIDBUILD_SDK_SOURCE_PATH,
        "gnu_extensions": False,
    }
    sdk_sources = [
        source for source in sources
        if source.get("name") == CUPIDBUILD_SDK_SOURCE_NAME
        or source.get("path") == CUPIDBUILD_SDK_SOURCE_PATH
    ]
    if sdk_sources:
        if sdk_sources != [sdk_source]:
            raise BootstrapError("Linux build plan uses a reserved SDK verifier source")
        if _build_plan_sha256(checked_plan) != CUPIDBUILD_SDK_LINUX_PLAN_SHA256:
            raise BootstrapError("checked SDK build plan differs")
        return deepcopy(checked_plan)

    sources_by_name = {str(source.get("name")): source for source in sources}
    for name, path, gnu_extensions in CANDIDATE_SOURCES:
        expected = {
            "gnu_extensions": gnu_extensions,
            "name": name,
            "path": path,
        }
        actual = sources_by_name.get(name)
        if actual is not None and actual != expected:
            raise BootstrapError(
                "Linux build plan uses the reserved candidate source "
                f"name: {name}"
            )
        if actual is None:
            sources.append(expected)

    raw_links = _require_object(
        checked_plan.get("links"), "build_plan.links"
    )
    if set(raw_links) not in (set(TOOL_NAMES), set(CANDIDATE_TOOL_NAMES)):
        raise BootstrapError("checked build plan tool links differ")
    links = {
        name: [
            str(item)
            for item in _require_list(
                raw_links.get(name), f"build_plan.links.{name}"
            )
        ]
        for name in TOOL_NAMES
    }
    if tuple(links["cupidobj"]) not in (
        EXPECTED_LINKS["cupidobj"], CANDIDATE_CUPIDOBJ_LINK
    ):
        raise BootstrapError("Linux build plan candidate link differs: cupidobj")
    links["cupidobj"] = list(CANDIDATE_CUPIDOBJ_LINK)
    raw_cupidbuild = raw_links.get("cupidbuild")
    if raw_cupidbuild is None:
        links["cupidbuild"] = list(CANDIDATE_CUPIDBUILD_LINK)
    else:
        cupidbuild_link = [
            str(item)
            for item in _require_list(
                raw_cupidbuild, "build_plan.links.cupidbuild"
            )
        ]
        if tuple(cupidbuild_link) not in (
            EARLIER_PROMOTED_CUPIDBUILD_LINK, ISO_BUNDLE_CUPIDBUILD_LINK,
            ISO_PUBLICATION_CUPIDBUILD_LINK, PROMOTED_CUPIDBUILD_LINK,
            CANDIDATE_CUPIDBUILD_LINK
        ):
            raise BootstrapError(
                "Linux build plan candidate link differs: cupidbuild"
            )
        links["cupidbuild"] = list(CANDIDATE_CUPIDBUILD_LINK)

    if include_sdk_verifier:
        sources.append(sdk_source)
        links["cupidbuild"].append(CUPIDBUILD_SDK_SOURCE_NAME)

    candidate = dict(checked_plan)
    candidate["sources"] = sources
    candidate["links"] = links
    return candidate


PREPROCESSOR_SDK_PLAN_SHA256 = "f6bec23553f1e92a9774ecf217ab5761ee2b58b7807caffeef424d6cf2bf69f6"
IR_SDK_PLAN_SHA256 = "61bc6e8a1b01c44795dddf393e2e8d8d08ec3643360156a951da921f4fd1cb48"
COMPILER_SDK_PLAN_SHA256 = "32ac47206d2854b4371753c84db8dd32cc95352cd3955b69801f72e6e5ec3b56"
CHECKOUT_SDK_PLAN_SHA256 = "35d398b35b5811cb13b16fcda01adc854ce0ea16e43b93b9fc3d018266dcc8e0"
CHECKOUT_WINDOWS_PLAN_SHA256 = "299ce440af490f74c49f19c2ed2327bb211d7919bd69c9f097692144713c1645"
PREPROCESSOR_MODULES = (
    "cupidc_pp_lex",
    "cupidc_pp_expand",
    "cupidc_pp_condition",
    "cupidc_pp_directives",
)


IR_MODULES = (
    "cupidc_ir_assembly",
    "cupidc_ir_types",
    "cupidc_ir_stack",
    "cupidc_ir_expressions",
    "cupidc_ir_arithmetic",
    "cupidc_ir_stores",
    "cupidc_ir_initializers",
    "cupidc_ir_control",
    "cupidc_ir_functions",
)


FRONTEND_MODULES = (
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
)


EMIT_MODULES = (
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
)


MACHINE_MODULES = {
    "x86": ("x86_decode", "x86_encode"),
    "cupidasm": ("cupidasm_elf", "cupidasm_expr", "cupidasm_layout", "cupidasm_lex", "cupidasm_parse", "cupidasm_raw"),
    "cupiddis": ("cupiddis_order", "cupiddis_policy", "cupiddis_raw", "cupiddis_render_code", "cupiddis_render_metadata"),
}


def _checkout_build_plan(
    checked_plan: dict[str, object], *, include_sdk_verifier: bool = False, include_ir: bool = True,
    include_compiler_modules: bool = True, include_machine_modules: bool = True,
) -> dict[str, object]:
    """Expand the separately compiled CupidC modules in a private copy of the checked build plan."""
    plan = _candidate_build_plan(checked_plan, include_sdk_verifier=include_sdk_verifier)
    sources = _require_list(plan["sources"], "checkout sources")
    links = _require_object(plan["links"], "checkout links")
    modules_by_owner = [("cupidc_pp", PREPROCESSOR_MODULES)]
    if include_ir:
        modules_by_owner.append(("cupidc_ir", IR_MODULES))
    if include_compiler_modules:
        modules_by_owner.extend((("cupidc_emit", EMIT_MODULES), ("cupidc_frontend", FRONTEND_MODULES)))
    if include_machine_modules:
        modules_by_owner.extend(MACHINE_MODULES.items())
    for owner, modules in modules_by_owner:
        names = [row["name"] for row in sources]
        selected_links = [objects for objects in links.values() if owner in objects]
        if names.count(owner) != 1 or not selected_links or any(
            objects.count(owner) != 1 for objects in selected_links
        ) or any(name in names or any(name in objects for objects in links.values()) for name in modules):
            raise BootstrapError(f"checkout module input roles differ: {owner}")
        source_start = names.index(owner) + 1
        sources[source_start:source_start] = [
            {"name": name, "path": f"/toolchain/{name}.cc", "gnu_extensions": False}
            for name in modules
        ]
        for objects in selected_links:
            link_start = objects.index(owner) + 1
            objects[link_start:link_start] = modules
    return plan


def _sdk_verifier_definitions(name: str, enabled: bool) -> list[str]:
    if enabled and name == CUPIDBUILD_SDK_SOURCE_NAME:
        return ["CUPID_TOOLCHAIN_MANIFEST_LIVE=1", "CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1"]
    if enabled and name == "cupidbuild_main":
        return ["CUPID_TOOLCHAIN_MANIFEST_LIVE=1"]
    if enabled and name == "seed_manifest":
        return ["CUPIDBUILD_SDK_SEED_PROFILE=1"]
    return []


def _plan_tool_names(
    raw_links: dict[str, object], label: str
) -> tuple[str, ...]:
    names = set(raw_links)
    if names == set(CANDIDATE_TOOL_NAMES):
        return CANDIDATE_TOOL_NAMES
    if names == set(TOOL_NAMES):
        return TOOL_NAMES
    raise BootstrapError(f"{label} tool links differ")


def _source_input_paths(
    source_root: Path,
    plan: dict[str, object],
    *,
    windows_utf8: bool = False,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = False,
    windows_observer_workers: bool = False,
) -> dict[str, Path]:
    if type(windows_utf8) is not bool:
        raise BootstrapError("Windows UTF-8 source selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path source selection must be Boolean")
    if windows_long_paths and not windows_utf8:
        raise BootstrapError("Windows long-path source selection requires UTF-8")
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link source selection must be Boolean")
    if windows_user_link_aliases and not windows_utf8:
        raise BootstrapError("Windows user-link source selection requires UTF-8")
    if type(windows_observer_workers) is not bool:
        raise BootstrapError("Windows observer-worker source selection must be Boolean")
    source_root = source_root.resolve()
    paths: list[Path] = []
    raw_sources = _require_list(plan.get("sources"), "build_plan.sources")
    for raw_source in raw_sources:
        source = _require_object(raw_source, "build source")
        logical_path = str(source["path"])
        paths.append(source_root / logical_path.lstrip("/"))
        if logical_path == "/toolchain/cupidbuild.cc":
            paths.extend(source_root / fragment for fragment in CUPIDBUILD_CORE_FRAGMENTS)
        if logical_path == "/toolchain/cupidbuild_host.cc":
            paths.extend(source_root / fragment for fragment in CUPIDBUILD_HOST_FRAGMENTS)
        if logical_path == "/toolchain/cupidobj.cc":
            paths.extend(source_root / fragment for fragment in CUPIDOBJ_FRAGMENTS)
        if logical_path == "/toolchain/fat16_names.cc":
            paths.append(source_root / "toolchain/fat16_name_profiles.inc")
        if logical_path == "/toolchain/cupidbuild_disk_integer.cc":
            paths.append(source_root / "toolchain/cupidbuild_disk_integer_tables.inc")

    startup = str(plan["startup"])
    paths.append(source_root / startup.lstrip("/"))
    paths.append(source_root / "link.ld")
    paths.append(
        source_root / "toolchain/hosted/i386-windows/start.asm"
    )
    paths.append(
        source_root / "toolchain/hosted/i386-windows/runtime.cc"
    )
    paths.append(
        source_root / "toolchain/hosted/i386-windows/tool_start.asm"
    )
    paths.append(
        source_root
        / "toolchain/hosted/i386-windows/publication_runtime.cc"
    )
    paths.append(
        source_root
        / "toolchain/hosted/i386-windows/publication_start.asm"
    )
    paths.append(
        source_root / "toolchain/hosted/i386-windows/cupidbuild_start.asm"
    )
    paths.append(
        source_root / "toolchain/tests/hosted_i386_windows_contract.cc"
    )
    paths.append(
        source_root
        / "toolchain/tests/hosted_i386_windows_runtime_contract.cc"
    )

    if windows_utf8:
        if not any(_require_object(row, "build source").get("path") == "/toolchain/path_encoding.cc"
                   for row in raw_sources):
            paths.append(source_root / "toolchain/path_encoding.cc")
        paths.extend(source_root / name for name in (
            "toolchain/path_encoding.h",
            "toolchain/hosted/i386-windows/windows_utf8.cc",
            "toolchain/hosted/i386-windows/utf8_tool_start.asm",
            "toolchain/hosted/i386-windows/utf8_publication_start.asm",
            "toolchain/hosted/i386-windows/utf8_cupidbuild_start.asm",
        ))
    if windows_long_paths:
        paths.append(source_root / "toolchain/hosted/i386-windows/utf8_long_path_start.asm")
    if windows_user_link_aliases:
        paths.append(source_root / "toolchain/hosted/i386-windows/final_path_start.asm")
    if windows_observer_workers:
        paths.append(source_root / "toolchain/hosted/i386-windows/observer_thread.asm")
    if _windows_generation_enabled(plan, windows_utf8, windows_long_paths,
                                   windows_user_link_aliases, windows_observer_workers):
        paths.extend(source_root / name for name in (
            "toolchain/cupidbuild_sdk_generation_windows.inc",
            "toolchain/hosted/i386-windows/generation_clock.asm",
        ))
    paths.extend(path for path in sorted((source_root / "toolchain").glob("*.h"))
                 if not (windows_utf8 and path.name == "path_encoding.h"))
    paths.extend(
        sorted(
            (
                source_root
                / "toolchain"
                / "hosted"
                / "i386-linux"
                / "include"
            ).glob("*.h")
        )
    )

    resolved: dict[str, Path] = {}
    for path in paths:
        if path.is_symlink():
            raise BootstrapError(
                f"source input may not be a symlink: {path}"
            )
        try:
            relative = path.resolve(strict=True).relative_to(source_root)
        except (OSError, ValueError) as error:
            raise BootstrapError(
                f"cannot resolve source input {path}: {error}"
            ) from error
        name = relative.as_posix()
        if name in resolved:
            raise BootstrapError(f"source input is duplicated: {name}")
        if not path.is_file():
            raise BootstrapError(f"source input is not a file: {name}")
        resolved[name] = path
    return resolved


def capture_source_snapshot(
    source_root: Path,
    plan: dict[str, object],
    *,
    windows_utf8: bool = False,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = False,
    windows_observer_workers: bool = False,
) -> dict[str, dict[str, object]]:
    """Hash every active toolchain source input in a build plan."""
    inventory: dict[str, dict[str, object]] = {}
    for name, path in sorted(_source_input_paths(source_root, plan,
            windows_utf8=windows_utf8, windows_long_paths=windows_long_paths,
            windows_user_link_aliases=windows_user_link_aliases,
            windows_observer_workers=windows_observer_workers).items()):
        try:
            data = path.read_bytes()
        except OSError as error:
            raise BootstrapError(
                f"cannot read source input {name}: {error}"
            ) from error
        inventory[name] = {
            "sha256": hashlib.sha256(data).hexdigest(),
            "size": len(data),
        }
    return inventory


def freeze_source_inputs(
    source_root: Path,
    plan: dict[str, object],
    snapshot_directory: Path,
    *,
    windows_utf8: bool = False,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = False,
    windows_observer_workers: bool = False,
) -> SourceInputs:
    """Copy one exact source closure into a private compiler root."""
    source_paths = _source_input_paths(
        source_root, plan, windows_utf8=windows_utf8, windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        windows_observer_workers=windows_observer_workers
    )
    if snapshot_directory.is_symlink():
        raise BootstrapError("frozen source directory may not be a symlink")
    if snapshot_directory.exists():
        if not snapshot_directory.is_dir():
            raise BootstrapError("frozen source path is not a directory")
        if any(snapshot_directory.iterdir()):
            raise BootstrapError("frozen source directory is not empty")
    else:
        snapshot_directory.mkdir(mode=0o700)
    snapshot_directory.chmod(0o700)
    snapshot_root = snapshot_directory.resolve()

    inventory: dict[str, dict[str, object]] = {}
    for name, path in sorted(source_paths.items()):
        try:
            data = path.read_bytes()
        except OSError as error:
            raise BootstrapError(
                f"cannot read source input {name}: {error}"
            ) from error
        destination = snapshot_root / name
        try:
            destination.parent.mkdir(
                mode=0o700, parents=True, exist_ok=True
            )
            destination.write_bytes(data)
            destination.chmod(0o600)
            frozen_data = destination.read_bytes()
        except OSError as error:
            raise BootstrapError(
                f"cannot freeze source input {name}: {error}"
            ) from error
        if frozen_data != data:
            raise BootstrapError(f"frozen source input differs: {name}")
        inventory[name] = {
            "sha256": hashlib.sha256(data).hexdigest(),
            "size": len(data),
        }
    frozen = SourceInputs(root=snapshot_root, inventory=inventory,
        windows_utf8=windows_utf8, windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        windows_observer_workers=windows_observer_workers)
    require_frozen_source_snapshot(frozen, plan)
    return frozen


def _source_snapshot_sha256(
    inventory: dict[str, dict[str, object]],
) -> str:
    encoded = json.dumps(
        inventory, sort_keys=True, separators=(",", ":"), ensure_ascii=True
    ).encode("ascii")
    return hashlib.sha256(encoded).hexdigest()


def _require_source_snapshot(
    source_root: Path,
    plan: dict[str, object],
    expected: dict[str, dict[str, object]],
    label: str,
    *,
    windows_utf8: bool = False,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = False,
    windows_observer_workers: bool = False,
) -> None:
    current = capture_source_snapshot(source_root, plan,
        windows_utf8=windows_utf8, windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        windows_observer_workers=windows_observer_workers)
    if current == expected:
        return
    changed = sorted(
        name
        for name in set(expected) | set(current)
        if expected.get(name) != current.get(name)
    )
    visible = ", ".join(changed[:3])
    if len(changed) > 3:
        visible += f", and {len(changed) - 3} more"
    raise BootstrapError(
        f"{label} changed during bootstrap: {visible}"
    )


def require_source_snapshot(
    source_root: Path,
    plan: dict[str, object],
    expected: dict[str, dict[str, object]],
    *,
    windows_utf8: bool = False,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = False,
    windows_observer_workers: bool = False,
) -> None:
    """Reject a build whose live source inputs changed after capture."""
    _require_source_snapshot(source_root, plan, expected, "source inputs",
        windows_utf8=windows_utf8, windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        windows_observer_workers=windows_observer_workers)


def require_frozen_source_snapshot(
    source_inputs: SourceInputs,
    plan: dict[str, object],
) -> None:
    """Reject mutation of the private source closure."""
    _require_source_snapshot(
        source_inputs.root,
        plan,
        source_inputs.inventory,
        "frozen source inputs",
        windows_utf8=source_inputs.windows_utf8,
        windows_long_paths=source_inputs.windows_long_paths,
        windows_user_link_aliases=source_inputs.windows_user_link_aliases,
        windows_observer_workers=source_inputs.windows_observer_workers,
    )


def require_source_closures(
    source_inputs: SourceInputs,
    live_source_root: Path,
    plan: dict[str, object],
) -> None:
    """Rehash the private compiler root and the live source closure."""
    require_frozen_source_snapshot(source_inputs, plan)
    require_source_snapshot(
        live_source_root, plan, source_inputs.inventory,
        windows_utf8=source_inputs.windows_utf8,
        windows_long_paths=source_inputs.windows_long_paths,
        windows_user_link_aliases=source_inputs.windows_user_link_aliases,
        windows_observer_workers=source_inputs.windows_observer_workers,
    )


def _file_backed_entry_offset(
    entry: int,
    virtual_address: int,
    virtual_size: int,
    file_offset: int,
    file_size: int,
    required_size: int,
) -> int | None:
    relative_entry = entry - virtual_address
    file_backed_size = min(virtual_size, file_size)
    if (
        relative_entry < 0
        or required_size < 0
        or relative_entry > file_backed_size - required_size
    ):
        return None
    return file_offset + relative_entry


def _validate_static_i386_elf_bytes(
    data: bytes,
    name: str,
    expected_entry: int,
) -> None:
    if len(data) < 52:
        raise BootstrapError(f"{name} has a truncated ELF32 header")
    if data[:7] != b"\x7fELF\x01\x01\x01":
        raise BootstrapError(f"{name} is not little-endian ELF32")
    (
        _identity,
        file_type,
        machine,
        version,
        entry,
        program_offset,
        _section_offset,
        _flags,
        header_size,
        program_entry_size,
        program_count,
        _section_entry_size,
        _section_count,
        _section_names,
    ) = struct.unpack_from("<16sHHIIIIIHHHHHH", data, 0)
    if file_type != 2 or machine != 3 or version != 1:
        raise BootstrapError(f"{name} is not an i386 executable")
    if entry != expected_entry:
        raise BootstrapError(
            f"{name} entry is 0x{entry:08x}, expected "
            f"0x{expected_entry:08x}"
        )
    if header_size != 52 or program_entry_size != 32 or program_count == 0:
        raise BootstrapError(f"{name} has an invalid program header table")
    program_bytes = program_entry_size * program_count
    if (
        program_offset > len(data)
        or program_bytes > len(data) - program_offset
    ):
        raise BootstrapError(f"{name} has a truncated program header table")
    load_count = 0
    entry_is_file_backed_executable = False
    for index in range(program_count):
        offset = program_offset + index * program_entry_size
        (
            segment_type,
            file_offset,
            virtual_address,
            _physical_address,
            file_size,
            memory_size,
            segment_flags,
            _alignment,
        ) = struct.unpack_from("<IIIIIIII", data, offset)
        if segment_type in (2, 3):
            raise BootstrapError(f"{name} is not statically linked")
        if segment_type == 1:
            load_count += 1
            if file_size > memory_size:
                raise BootstrapError(
                    f"{name} has a load segment smaller than its file data"
                )
            if (
                file_offset > len(data)
                or file_size > len(data) - file_offset
            ):
                raise BootstrapError(
                    f"{name} has a truncated load segment"
                )
            if segment_flags & 0x3 == 0x3:
                raise BootstrapError(
                    f"{name} has a writable executable segment"
                )
            if (
                segment_flags & 0x1
                and _file_backed_entry_offset(
                    entry,
                    virtual_address,
                    memory_size,
                    file_offset,
                    file_size,
                    1,
                )
                is not None
            ):
                entry_is_file_backed_executable = True
    if load_count == 0:
        raise BootstrapError(f"{name} has no loadable segment")
    if not entry_is_file_backed_executable:
        raise BootstrapError(
            f"{name} entry is not in executable file bytes"
        )


def _validate_static_i386_elf(path: Path, expected_entry: int) -> None:
    _validate_static_i386_elf_bytes(
        path.read_bytes(), path.name, expected_entry
    )


_FIXED_PE32_DOS_STUB = bytes.fromhex(
    "4d5a90000300000004000000ffff0000"
    "b8000000000000004000000000000000"
    "00000000000000000000000000000000"
    "00000000000000000000000080000000"
    "0e1fba0e00b409cd21b8014ccd215468"
    "69732070726f6772616d2063616e6e6f"
    "742062652072756e20696e20444f5320"
    "6d6f64652e0d0d0a2400000000000000"
)


def _validate_static_i386_pe32_bytes(
    data: bytes,
    name: str,
    expected_entry: int,
    expected_imports: Sequence[tuple[str, Sequence[str]]] = (),
) -> None:
    has_imports = bool(expected_imports)

    def require_range(offset: int, size: int, label: str) -> None:
        if offset < 0 or size < 0 or offset > len(data) - size:
            raise BootstrapError(f"{name} has a truncated {label}")

    def read_u16(offset: int, label: str) -> int:
        require_range(offset, 2, label)
        return struct.unpack_from("<H", data, offset)[0]

    def read_u32(offset: int, label: str) -> int:
        require_range(offset, 4, label)
        return struct.unpack_from("<I", data, offset)[0]

    require_range(0, len(_FIXED_PE32_DOS_STUB), "DOS header")
    if data[: len(_FIXED_PE32_DOS_STUB)] != _FIXED_PE32_DOS_STUB:
        raise BootstrapError(f"{name} has a noncanonical DOS stub")
    pe_offset = read_u32(0x3C, "DOS PE offset")
    require_range(pe_offset, 24, "PE and COFF headers")
    if data[pe_offset : pe_offset + 4] != b"PE\0\0":
        raise BootstrapError(f"{name} has no PE signature")
    (
        machine,
        section_count,
        timestamp,
        symbol_table,
        symbol_count,
        optional_size,
        characteristics,
    ) = struct.unpack_from("<HHIIIHH", data, pe_offset + 4)
    if (
        machine != 0x014C
        or section_count == 0
        or section_count > (5 if has_imports else 4)
        or timestamp != 0
        or symbol_table != 0
        or symbol_count != 0
        or optional_size != 0x00E0
        or characteristics != 0x0103
    ):
        raise BootstrapError(f"{name} has an invalid PE32 COFF header")
    optional_offset = pe_offset + 24
    require_range(optional_offset, optional_size, "PE32 optional header")
    if read_u16(optional_offset, "PE32 magic") != 0x010B:
        raise BootstrapError(f"{name} is not PE32")
    linker_major = data[optional_offset + 2]
    linker_minor = data[optional_offset + 3]
    code_size = read_u32(optional_offset + 4, "PE32 code size")
    initialized_size = read_u32(
        optional_offset + 8, "PE32 initialized data size"
    )
    uninitialized_size = read_u32(
        optional_offset + 12, "PE32 uninitialized data size"
    )
    entry_rva = read_u32(optional_offset + 16, "PE32 entry RVA")
    base_of_code = read_u32(optional_offset + 20, "PE32 code base")
    base_of_data = read_u32(optional_offset + 24, "PE32 data base")
    image_base = read_u32(optional_offset + 28, "PE32 image base")
    section_alignment = read_u32(
        optional_offset + 32, "PE32 section alignment"
    )
    file_alignment = read_u32(
        optional_offset + 36, "PE32 file alignment"
    )
    image_size = read_u32(optional_offset + 56, "PE32 image size")
    headers_size = read_u32(optional_offset + 60, "PE32 header size")
    checksum = read_u32(optional_offset + 64, "PE32 checksum")
    subsystem = read_u16(optional_offset + 68, "PE32 subsystem")
    dll_characteristics = read_u16(
        optional_offset + 70, "PE32 DLL characteristics"
    )
    stack_reserve = read_u32(optional_offset + 72, "PE32 stack reserve")
    stack_commit = read_u32(optional_offset + 76, "PE32 stack commit")
    heap_reserve = read_u32(optional_offset + 80, "PE32 heap reserve")
    heap_commit = read_u32(optional_offset + 84, "PE32 heap commit")
    loader_flags = read_u32(optional_offset + 88, "PE32 loader flags")
    directory_count = read_u32(
        optional_offset + 92, "PE32 directory count"
    )
    if (
        linker_major != 0
        or linker_minor != 0
        or image_base != 0x00400000
        or section_alignment != 0x1000
        or file_alignment != 0x0200
        or read_u16(optional_offset + 40, "PE32 OS major version") != 6
        or read_u16(optional_offset + 42, "PE32 OS minor version") != 0
        or read_u16(optional_offset + 44, "PE32 image major version") != 0
        or read_u16(optional_offset + 46, "PE32 image minor version") != 0
        or read_u16(optional_offset + 48, "PE32 subsystem major version")
        != 6
        or read_u16(optional_offset + 50, "PE32 subsystem minor version")
        != 0
        or read_u32(optional_offset + 52, "PE32 Win32 version") != 0
        or image_size == 0
        or image_size % section_alignment != 0
        or headers_size == 0
        or headers_size % file_alignment != 0
        or headers_size > len(data)
        or checksum != 0
        or subsystem != 3
        or dll_characteristics != 0x0100
        or stack_reserve != 0x00100000
        or stack_commit != 0x00100000
        or heap_reserve != 0x00100000
        or heap_commit != 0x00001000
        or loader_flags != 0
        or directory_count != 16
        or expected_entry < image_base
        or entry_rva != expected_entry - image_base
    ):
        raise BootstrapError(f"{name} has an invalid PE32 image layout")
    directories = []
    for directory in range(directory_count):
        offset = optional_offset + 96 + directory * 8
        entry = (
            read_u32(offset, "PE32 directory RVA"),
            read_u32(offset + 4, "PE32 directory size"),
        )
        directories.append(entry)
        if directory not in ((1, 12) if has_imports else ()) and entry != (
            0,
            0,
        ):
            raise BootstrapError(
                f"{name} has an unexpected PE32 data directory"
            )
    if has_imports and (directories[1] == (0, 0) or directories[12] == (0, 0)):
        raise BootstrapError(f"{name} omits its PE32 import directories")
    section_offset = optional_offset + optional_size
    require_range(
        section_offset, section_count * 40, "PE32 section table"
    )
    section_table_end = section_offset + section_count * 40
    expected_headers_size = (
        (section_table_end + file_alignment - 1)
        // file_alignment
        * file_alignment
    )
    if headers_size != expected_headers_size or any(
        data[section_table_end:headers_size]
    ):
        raise BootstrapError(
            f"{name} has a noncanonical PE32 header extent"
        )
    expected_sections = {
        ".text": (0, 0x60000020),
        ".rodata": (1, 0x40000040),
        ".data": (2, 0xC0000040),
        ".bss": (3, 0xC0000080),
    }
    if has_imports:
        expected_sections[".idata"] = (4, 0xC0000040)
    entry_is_file_backed_executable = False
    previous_section_rank = -1
    expected_virtual_address = section_alignment
    expected_raw_offset = headers_size
    greatest_virtual_end = headers_size
    expected_code_size = 0
    expected_initialized_size = 0
    expected_uninitialized_size = 0
    expected_base_of_code = 0
    expected_base_of_data = 0
    sections = {}
    for index in range(section_count):
        offset = section_offset + index * 40
        raw_name = data[offset : offset + 8]
        name = raw_name.split(b"\0", 1)[0].decode("ascii", errors="replace")
        virtual_size, virtual_address, raw_size, raw_offset = (
            struct.unpack_from("<IIII", data, offset + 8)
        )
        sections[name] = (
            virtual_address,
            virtual_size,
            raw_offset,
            raw_size,
        )
        section_characteristics = read_u32(
            offset + 36, "PE32 section characteristics"
        )
        expected = expected_sections.get(name)
        if (
            expected is None
            or expected[0] <= previous_section_rank
            or section_characteristics != expected[1]
            or raw_name != name.encode("ascii").ljust(8, b"\0")
            or read_u32(offset + 24, "PE32 relocation offset") != 0
            or read_u32(offset + 28, "PE32 line offset") != 0
            or read_u16(offset + 32, "PE32 relocation count") != 0
            or read_u16(offset + 34, "PE32 line count") != 0
        ):
            raise BootstrapError(
                f"{name} has an invalid PE32 section profile"
            )
        previous_section_rank = expected[0]
        if virtual_size == 0:
            raise BootstrapError(f"{name} has an empty PE32 section")
        if virtual_address != expected_virtual_address:
            raise BootstrapError(
                f"{name} has a noncanonical PE32 section address"
            )
        virtual_end = virtual_address + virtual_size
        if virtual_end > image_size:
            raise BootstrapError(
                f"{name} has a PE32 section outside its image"
            )
        greatest_virtual_end = max(greatest_virtual_end, virtual_end)
        expected_virtual_address = (
            (virtual_address + virtual_size + section_alignment - 1)
            // section_alignment
            * section_alignment
        )
        if raw_size != 0:
            expected_section_raw_size = (
                (virtual_size + file_alignment - 1)
                // file_alignment
                * file_alignment
            )
            if (
                name == ".bss"
                or raw_offset != expected_raw_offset
                or raw_offset < headers_size
                or raw_size != expected_section_raw_size
                or virtual_size > raw_size
            ):
                raise BootstrapError(
                    f"{name} has an invalid PE32 file section"
                )
            require_range(raw_offset, raw_size, "PE32 section data")
            if any(data[raw_offset + virtual_size : raw_offset + raw_size]):
                raise BootstrapError(
                    f"{name} has nonzero PE32 section padding"
                )
            expected_raw_offset = raw_offset + raw_size
        elif raw_offset != 0 or name != ".bss":
            raise BootstrapError(
                f"{name} has an invalid empty PE32 section"
            )
        if name == ".text":
            expected_code_size += raw_size
            expected_base_of_code = virtual_address
        elif name == ".bss":
            expected_uninitialized_size += virtual_size
            if expected_base_of_data == 0:
                expected_base_of_data = virtual_address
        else:
            expected_initialized_size += raw_size
            if expected_base_of_data == 0:
                expected_base_of_data = virtual_address
        if (
            section_characteristics & 0x20000000
            and _file_backed_entry_offset(
                entry_rva,
                virtual_address,
                virtual_size,
                raw_offset,
                raw_size,
                1,
            )
            is not None
        ):
            entry_is_file_backed_executable = True
    expected_image_size = (
        (greatest_virtual_end + section_alignment - 1)
        // section_alignment
        * section_alignment
    )
    if (
        previous_section_rank < 0
        or expected_raw_offset != len(data)
        or expected_image_size != image_size
        or code_size != expected_code_size
        or initialized_size != expected_initialized_size
        or uninitialized_size != expected_uninitialized_size
        or base_of_code != expected_base_of_code
        or base_of_data != expected_base_of_data
    ):
        raise BootstrapError(f"{name} has an invalid PE32 image extent")
    if not entry_is_file_backed_executable:
        raise BootstrapError(
            f"{name} entry is not file-backed PE32 executable code"
        )
    if has_imports:
        if ".idata" not in sections:
            raise BootstrapError(f"{name} omits its PE32 import section")

        (
            idata_virtual_address,
            idata_virtual_size,
            idata_raw_offset,
            idata_raw_size,
        ) = sections[".idata"]

        def rva_extent(
            rva: int, size: int, label: str
        ) -> tuple[int, int]:
            relative_rva = rva - idata_virtual_address
            if (
                idata_raw_size
                and relative_rva >= 0
                and size <= idata_raw_size - relative_rva
                and size <= idata_virtual_size - relative_rva
            ):
                return (
                    idata_raw_offset + relative_rva,
                    idata_raw_offset
                    + min(idata_raw_size, idata_virtual_size),
                )
            raise BootstrapError(f"{name} has an invalid {label} RVA")

        def rva_offset(rva: int, size: int, label: str) -> int:
            return rva_extent(rva, size, label)[0]

        def rva_string(rva: int, label: str) -> str:
            offset, section_end = rva_extent(rva, 1, label)
            end = data.find(b"\0", offset, section_end)
            if end < 0:
                raise BootstrapError(
                    f"{name} has an unterminated {label}"
                )
            try:
                return data[offset:end].decode("ascii")
            except UnicodeDecodeError as error:
                raise BootstrapError(
                    f"{name} has a non-ASCII {label}"
                ) from error

        import_rva, import_size = directories[1]
        expected_import_size = (len(expected_imports) + 1) * 20
        if (
            import_rva != idata_virtual_address
            or import_size != expected_import_size
        ):
            raise BootstrapError(
                f"{name} has a noncanonical PE32 import directory"
            )
        descriptor_offset = rva_offset(
            import_rva, expected_import_size, "import directory"
        )
        descriptors: list[tuple[int, int, int]] = []
        for library_index, (library, procedures) in enumerate(
            expected_imports
        ):
            descriptor = struct.unpack_from(
                "<IIIII", data, descriptor_offset + library_index * 20
            )
            lookup_rva, timestamp, forwarder, name_rva, iat_rva = descriptor
            if timestamp != 0 or forwarder != 0:
                raise BootstrapError(
                    f"{name} has a stateful PE32 import descriptor"
                )
            descriptors.append((lookup_rva, name_rva, iat_rva))

        if any(
            data[
                descriptor_offset + len(expected_imports) * 20 :
                descriptor_offset + (len(expected_imports) + 1) * 20
            ]
        ):
            raise BootstrapError(
                f"{name} has no null PE32 import descriptor"
            )

        cursor = expected_import_size
        lookup_offsets: list[int] = []
        for (lookup_rva, _name_rva, _iat_rva), (
            _library,
            procedures,
        ) in zip(descriptors, expected_imports):
            thunk_size = (len(procedures) + 1) * 4
            if lookup_rva != idata_virtual_address + cursor:
                raise BootstrapError(
                    f"{name} has a noncanonical PE32 import lookup layout"
                )
            lookup_offsets.append(
                rva_offset(lookup_rva, thunk_size, "import lookup table")
            )
            cursor += thunk_size

        first_iat = idata_virtual_address + cursor
        iat_offsets: list[int] = []
        for (_lookup_rva, _name_rva, iat_rva), (
            _library,
            procedures,
        ) in zip(descriptors, expected_imports):
            thunk_size = (len(procedures) + 1) * 4
            if iat_rva != idata_virtual_address + cursor:
                raise BootstrapError(
                    f"{name} has a noncanonical PE32 import address layout"
                )
            iat_offsets.append(
                rva_offset(iat_rva, thunk_size, "import address table")
            )
            cursor += thunk_size
        iat_end = idata_virtual_address + cursor

        for (_lookup_rva, name_rva, _iat_rva), (
            library,
            _procedures,
        ) in zip(descriptors, expected_imports):
            encoded_library = library.encode("ascii") + b"\0"
            if name_rva != idata_virtual_address + cursor:
                raise BootstrapError(
                    f"{name} has a noncanonical PE32 import name layout"
                )
            library_offset = rva_offset(
                name_rva, len(encoded_library), "import library"
            )
            if rva_string(name_rva, "import library") != library or data[
                library_offset : library_offset + len(encoded_library)
            ] != encoded_library:
                raise BootstrapError(
                    f"{name} has an unexpected PE32 import library"
                )
            cursor += len(encoded_library)

        for library_index, (_library, procedures) in enumerate(
            expected_imports
        ):
            lookup_offset = lookup_offsets[library_index]
            iat_offset = iat_offsets[library_index]
            for procedure_index, procedure in enumerate(procedures):
                lookup = read_u32(
                    lookup_offset + procedure_index * 4,
                    "PE32 import lookup entry",
                )
                iat = read_u32(
                    iat_offset + procedure_index * 4,
                    "PE32 import address entry",
                )
                if cursor & 1:
                    alignment_offset = rva_offset(
                        idata_virtual_address + cursor,
                        1,
                        "import name alignment",
                    )
                    if data[alignment_offset] != 0:
                        raise BootstrapError(
                            f"{name} has nonzero PE32 import alignment"
                        )
                    cursor += 1
                expected_hint_rva = idata_virtual_address + cursor
                encoded_procedure = procedure.encode("ascii") + b"\0"
                hint_offset = rva_offset(
                    expected_hint_rva,
                    2 + len(encoded_procedure),
                    "import hint and name",
                )
                if (
                    lookup != expected_hint_rva
                    or iat != lookup
                    or read_u16(hint_offset, "PE32 import hint") != 0
                    or data[
                        hint_offset + 2 :
                        hint_offset + 2 + len(encoded_procedure)
                    ]
                    != encoded_procedure
                    or rva_string(expected_hint_rva + 2, "import procedure")
                    != procedure
                ):
                    raise BootstrapError(
                        f"{name} has an unexpected PE32 import procedure"
                    )
                cursor += 2 + len(encoded_procedure)
            if (
                read_u32(
                    lookup_offset + len(procedures) * 4,
                    "PE32 import lookup terminator",
                )
                != 0
                or read_u32(
                    iat_offset + len(procedures) * 4,
                    "PE32 import address terminator",
                )
                != 0
            ):
                raise BootstrapError(
                    f"{name} has an unterminated PE32 import thunk table"
                )

        if cursor != idata_virtual_size:
            raise BootstrapError(
                f"{name} has a noncanonical PE32 import section extent"
            )
        if directories[12] != (first_iat, iat_end - first_iat):
            raise BootstrapError(
                f"{name} has a noncanonical PE32 IAT directory"
            )


def _validate_static_i386_pe32(
    path: Path,
    expected_entry: int,
    expected_imports: Sequence[tuple[str, Sequence[str]]] = (),
) -> None:
    _validate_static_i386_pe32_bytes(
        path.read_bytes(), path.name, expected_entry, expected_imports
    )


def _validate_i386_relocatable(path: Path) -> None:
    data = path.read_bytes()
    if len(data) < 52 or data[:7] != b"\x7fELF\x01\x01\x01":
        raise BootstrapError(f"{path.name} is not little-endian ELF32")
    file_type, machine, version = struct.unpack_from("<HHI", data, 16)
    if file_type != 1 or machine != 3 or version != 1:
        raise BootstrapError(f"{path.name} is not an i386 relocatable object")


def _run_clean(
    runner: ToolRunner,
    executable: Path,
    arguments: Sequence[str | Path],
    label: str,
    timeout: int,
) -> subprocess.CompletedProcess[str]:
    try:
        result = runner.run(executable, arguments, timeout)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise BootstrapError(f"{label} could not run: {error}") from error
    if result.returncode != 0:
        details = result.stderr.strip() or result.stdout.strip()
        suffix = f": {details}" if details else ""
        raise BootstrapError(
            f"{label} failed with status {result.returncode}{suffix}"
        )
    if result.stdout != "" or result.stderr != "":
        raise BootstrapError(f"{label} produced unexpected command output")
    return result


def _certify_relocatable_code_anchors(
    runner: ToolRunner,
    cupiddis: Path,
    object_path: Path,
    label: str,
) -> None:
    _run_clean(
        runner,
        cupiddis,
        (
            "--require-known",
            "--require-local-targets",
            "--require-code-anchors",
            object_path,
        ),
        f"{label} CupidDis code anchors",
        120,
    )


def _logical_path(root: Path, path: Path) -> str:
    try:
        relative = path.resolve().relative_to(root.resolve())
    except ValueError as error:
        raise BootstrapError(
            f"bootstrap output must stay under the source root: {path}"
        ) from error
    return "/" + relative.as_posix()


def _validate_build_plan(
    manifest: dict[str, object], *, promoted: bool = False
) -> None:
    plan = _require_object(manifest.get("build_plan"), "build_plan")
    _require_exact_keys(
        plan,
        {
            "include_arguments",
            "links",
            "producer_tools",
            "sources",
            "startup",
            "workers",
        },
        "build plan",
    )
    includes = _require_list(
        plan.get("include_arguments"), "build_plan.include_arguments"
    )
    if tuple(includes) != EXPECTED_INCLUDE_ARGUMENTS:
        raise BootstrapError("build plan include arguments differ")
    if plan.get("startup") != EXPECTED_STARTUP:
        raise BootstrapError("build plan startup source differs")
    workers = plan.get("workers")
    if type(workers) is not int:
        raise BootstrapError("build plan workers type differs")
    if workers != 2:
        raise BootstrapError("build plan must use two workers")
    producers = _require_list(
        plan.get("producer_tools"), "build_plan.producer_tools"
    )
    if tuple(producers) != PRODUCER_NAMES:
        raise BootstrapError("build plan producer tools differ")

    digest = manifest.get("build_plan_sha256")
    sdk_profile = promoted and digest == CUPIDBUILD_SDK_LINUX_PLAN_SHA256
    source_owner = promoted and (
        sdk_profile or digest == "e58a047f92d21a9ffbae6cc19726477f95ca3a872f1238d9cbab58dae950faaa"
    )
    expected_sources = (
        (*EXPECTED_SOURCES, *CANDIDATE_SOURCES) if source_owner else
        (*EXPECTED_SOURCES, *PROMOTED_SOURCES) if promoted else EXPECTED_SOURCES
    )
    if sdk_profile:
        expected_sources = (*expected_sources, (CUPIDBUILD_SDK_SOURCE_NAME, CUPIDBUILD_SDK_SOURCE_PATH, False))
    sources = _require_list(plan.get("sources"), "build_plan.sources")
    if len(sources) != len(expected_sources):
        raise BootstrapError(
            "build plan must contain "
            f"{len(expected_sources)} C sources"
        )
    actual_sources: list[tuple[str, str, bool]] = []
    for index, raw_source in enumerate(sources):
        source = _require_object(
            raw_source, f"build_plan.sources[{index}]"
        )
        _require_exact_keys(
            source,
            {"gnu_extensions", "name", "path"},
            f"build source {source.get('name', index)}",
        )
        name = source.get("name")
        logical_path = source.get("path")
        extensions = source.get("gnu_extensions")
        if not isinstance(name, str) or not name:
            raise BootstrapError(f"build source {index} has no name")
        if (
            not isinstance(logical_path, str)
            or not logical_path.startswith("/toolchain/")
            or not logical_path.endswith(".cc")
        ):
            raise BootstrapError(f"build source path is invalid: {name}")
        if not isinstance(extensions, bool):
            raise BootstrapError(
                f"build source GNU mode is invalid: {name}"
            )
        actual_sources.append((name, logical_path, extensions))
    if tuple(actual_sources) != expected_sources:
        raise BootstrapError("build plan sources differ")

    links = _require_object(plan.get("links"), "build_plan.links")
    expected_links = dict(EXPECTED_LINKS)
    if promoted:
        expected_links["cupidbuild"] = (
            CANDIDATE_CUPIDBUILD_LINK if source_owner else PROMOTED_CUPIDBUILD_LINK
        )
        if sdk_profile:
            expected_links["cupidbuild"] = (*expected_links["cupidbuild"], CUPIDBUILD_SDK_SOURCE_NAME)
        expected_links["cupidobj"] = PROMOTED_CUPIDOBJ_LINK
    if set(links) != set(expected_links):
        raise BootstrapError("build plan tool links differ")
    for name, expected in expected_links.items():
        raw_order = _require_list(
            links.get(name), f"build_plan.links.{name}"
        )
        if tuple(raw_order) != expected:
            raise BootstrapError(f"build plan link order differs: {name}")


def _decode_seed_manifest(encoded: bytes) -> dict[str, object]:
    if b"\\" in encoded:
        raise BootstrapError("manifest strings may not use escapes")
    raw_manifest = json.loads(
        encoded.decode("utf-8"),
        object_pairs_hook=_manifest_object,
    )
    return _require_object(raw_manifest, "manifest")


def _read_manifest_capture(
    manifest_path: Path,
) -> tuple[dict[str, object], bytes]:
    if manifest_path.is_symlink():
        raise BootstrapError("manifest may not be a symlink")
    try:
        encoded = manifest_path.read_bytes()
        manifest = _decode_seed_manifest(encoded)
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise BootstrapError(f"cannot read {manifest_path}: {error}") from error
    return manifest, encoded


def _require_seed_pair_identity(
    execution_seed: SeedInputs, plan_seed: SeedInputs
) -> None:
    execution_schema = execution_seed.manifest.get("schema")
    plan_schema = plan_seed.manifest.get("schema")
    execution_promoted = execution_schema == PROMOTED_WINDOWS_SEED_SCHEMA
    plan_promoted = plan_schema == PROMOTED_SEED_SCHEMA
    if execution_promoted != plan_promoted:
        raise BootstrapError(
            "native Windows bootstrap seed generation differs"
        )
    execution_provenance = _require_object(
        execution_seed.manifest.get("provenance"),
        "Windows execution seed provenance",
    )
    plan_provenance = _require_object(
        plan_seed.manifest.get("provenance"), "Linux plan seed provenance"
    )
    for field, label in (
        ("source_revision", "source revision"),
        ("source_snapshot_sha256", "source snapshot"),
    ):
        if execution_provenance.get(field) != plan_provenance.get(field):
            raise BootstrapError(
                f"native Windows bootstrap seed {label} differs"
            )
    if execution_promoted and execution_provenance.get(
        "plan_seed_manifest_sha256"
    ) != plan_seed.manifest_sha256:
        raise BootstrapError(
            "native Windows bootstrap plan seed manifest differs"
        )


def _verify_seed_manifest_data(
    manifest: dict[str, object],
    read_artifact: Callable[[str, str], bytes],
) -> dict[str, bytes]:
    schema = manifest.get("schema")
    supported_schemas = {
        SEED_SCHEMA,
        WINDOWS_SEED_SCHEMA,
        PROMOTED_SEED_SCHEMA,
        PROMOTED_WINDOWS_SEED_SCHEMA,
    }
    if schema not in supported_schemas:
        raise BootstrapError("manifest schema is unsupported")
    is_windows_seed = schema in (
        WINDOWS_SEED_SCHEMA,
        PROMOTED_WINDOWS_SEED_SCHEMA,
    )
    promoted = schema in (
        PROMOTED_SEED_SCHEMA,
        PROMOTED_WINDOWS_SEED_SCHEMA,
    )
    _require_exact_keys(
        manifest,
        (
            {"artifacts", "provenance", "schema", "target"}
            if is_windows_seed
            else {
                "artifacts",
                "build_plan",
                "build_plan_sha256",
                "provenance",
                "schema",
                "target",
            }
        ),
        "manifest",
    )
    expected_target = (
        EXPECTED_WINDOWS_TARGET if is_windows_seed else EXPECTED_TARGET
    )
    target = _require_object(manifest.get("target"), "target")
    _require_exact_keys(target, set(expected_target), "manifest target")
    for field, expected in expected_target.items():
        actual = target.get(field)
        if type(actual) is not type(expected):
            raise BootstrapError(
                f"manifest target field type differs: {field}"
            )
        if actual != expected:
            raise BootstrapError("manifest target differs")

    provenance = _require_object(
        manifest.get("provenance"), "provenance"
    )
    if is_windows_seed and promoted:
        _require_exact_keys(
            provenance,
            {
                "artifact_generation",
                "fixed_point_command",
                "fixed_point_result",
                "linux_candidate_build_plan_sha256",
                "native_build_plan_sha256",
                "plan_seed_manifest_sha256",
                "parent_execution_seed_manifest_sha256",
                "parent_execution_seed_source_revision",
                "parent_plan_seed_manifest_sha256",
                "parent_plan_seed_source_revision",
                "producer_lineage",
                "source_input_count",
                "source_revision",
                "source_snapshot_sha256",
            },
            "provenance",
        )
        if provenance.get("artifact_generation") != (
            "paired-stage-four-six-tool-native-windows"
        ):
            raise BootstrapError("Windows seed generation differs")
        _require_lower_hex(
            provenance.get("source_revision"), 40, "source revision"
        )
        _require_lower_hex(
            provenance.get("source_snapshot_sha256"),
            64,
            "source snapshot",
        )
        if provenance.get("source_revision") != PROMOTED_SOURCE_REVISION:
            raise BootstrapError("source revision differs")
        if provenance.get("source_snapshot_sha256") != (
            PROMOTED_SOURCE_SNAPSHOT_SHA256
        ):
            raise BootstrapError("source snapshot differs")
        source_input_count = provenance.get("source_input_count")
        if (
            type(source_input_count) is not int
            or source_input_count != PROMOTED_SOURCE_INPUT_COUNT
        ):
            raise BootstrapError("source input count differs")
        if provenance.get("parent_execution_seed_source_revision") != (
            PROMOTION_PARENT_SOURCE_REVISION
        ):
            raise BootstrapError("parent execution seed revision differs")
        if provenance.get("parent_execution_seed_manifest_sha256") != (
            PROMOTION_PARENT_WINDOWS_MANIFEST_SHA256
        ):
            raise BootstrapError("parent execution seed manifest differs")
        if provenance.get("parent_plan_seed_source_revision") != (
            PROMOTION_PARENT_SOURCE_REVISION
        ):
            raise BootstrapError("parent plan seed revision differs")
        if provenance.get("parent_plan_seed_manifest_sha256") != (
            PROMOTION_PARENT_LINUX_MANIFEST_SHA256
        ):
            raise BootstrapError("parent plan seed manifest differs")
        if provenance.get("linux_candidate_build_plan_sha256") != (
            PROMOTED_LINUX_PLAN_SHA256
        ):
            raise BootstrapError("Linux candidate build plan differs")
        if provenance.get("native_build_plan_sha256") != (
            PROMOTED_WINDOWS_PLAN_SHA256
        ):
            raise BootstrapError("native build plan differs")
        _require_lower_hex(
            provenance.get("plan_seed_manifest_sha256"),
            64,
            "plan seed manifest SHA-256",
        )
        if provenance.get("producer_lineage") != (
            EXPECTED_WINDOWS_PRODUCER_LINEAGE
        ):
            raise BootstrapError("producer lineage differs")
    elif is_windows_seed:
        _require_exact_keys(
            provenance,
            {
                "artifact_generation",
                "fixed_point_command",
                "fixed_point_result",
                "parent_seed_manifest_sha256",
                "parent_seed_source_revision",
                "producer_lineage",
                "source_input_count",
                "source_revision",
                "source_snapshot_sha256",
            },
            "provenance",
        )
        if provenance.get("artifact_generation") != (
            "paired-stage-four-native-windows"
        ):
            raise BootstrapError("Windows seed generation differs")
        if provenance.get("source_revision") != (
            WINDOWS_SEED_SOURCE_REVISION
        ):
            raise BootstrapError("source revision differs")
        if provenance.get("source_snapshot_sha256") != (
            WINDOWS_SEED_SOURCE_SNAPSHOT_SHA256
        ):
            raise BootstrapError("source snapshot differs")
        source_input_count = provenance.get("source_input_count")
        if type(source_input_count) is not int or source_input_count != 50:
            raise BootstrapError("source input count differs")
        if provenance.get("parent_seed_source_revision") != (
            WINDOWS_SEED_PARENT_SOURCE_REVISION
        ):
            raise BootstrapError("parent seed source revision differs")
        if provenance.get("parent_seed_manifest_sha256") != (
            WINDOWS_SEED_PARENT_MANIFEST_SHA256
        ):
            raise BootstrapError("parent seed manifest differs")
        if provenance.get("producer_lineage") != (
            EXPECTED_WINDOWS_PRODUCER_LINEAGE
        ):
            raise BootstrapError("producer lineage differs")
    elif promoted:
        _require_exact_keys(
            provenance,
            {
                "artifact_generation",
                "fixed_point_command",
                "fixed_point_result",
                "parent_seed_manifest_sha256",
                "parent_seed_source_revision",
                "producer_lineage",
                "seed_generation",
                "source_input_count",
                "source_revision",
                "source_snapshot_sha256",
            },
            "provenance",
        )
        if provenance.get("artifact_generation") != (
            "paired-stage-four-six-tool"
        ):
            raise BootstrapError("Linux seed generation differs")
        _require_lower_hex(
            provenance.get("source_revision"), 40, "source revision"
        )
        _require_lower_hex(
            provenance.get("source_snapshot_sha256"),
            64,
            "source snapshot",
        )
        if provenance.get("source_revision") != PROMOTED_SOURCE_REVISION:
            raise BootstrapError("source revision differs")
        if provenance.get("source_snapshot_sha256") != (
            PROMOTED_SOURCE_SNAPSHOT_SHA256
        ):
            raise BootstrapError("source snapshot differs")
        if provenance.get("seed_generation") != "stage-four":
            raise BootstrapError("seed generation differs")
        source_input_count = provenance.get("source_input_count")
        if (
            type(source_input_count) is not int
            or source_input_count != PROMOTED_SOURCE_INPUT_COUNT
        ):
            raise BootstrapError("source input count differs")
        if provenance.get("parent_seed_source_revision") != (
            PROMOTION_PARENT_SOURCE_REVISION
        ):
            raise BootstrapError("parent seed source revision differs")
        if provenance.get("parent_seed_manifest_sha256") != (
            PROMOTION_PARENT_LINUX_MANIFEST_SHA256
        ):
            raise BootstrapError("parent seed manifest differs")
        if provenance.get("producer_lineage") != EXPECTED_PRODUCER_LINEAGE:
            raise BootstrapError("producer lineage differs")
    else:
        _require_exact_keys(
            provenance,
            {
                "fixed_point_command",
                "fixed_point_result",
                "producer_lineage",
                "seed_generation",
                "source_input_count",
                "source_revision",
                "source_snapshot_sha256",
            },
            "provenance",
        )
        revision = provenance.get("source_revision")
        if revision != SEED_SOURCE_REVISION:
            raise BootstrapError("source revision differs")
        if provenance.get("seed_generation") != "stage-four":
            raise BootstrapError("seed generation differs")
        source_input_count = provenance.get("source_input_count")
        if (
            type(source_input_count) is not int
            or source_input_count != SEED_SOURCE_INPUT_COUNT
        ):
            raise BootstrapError("source input count differs")
        if provenance.get("source_snapshot_sha256") != (
            SEED_SOURCE_SNAPSHOT_SHA256
        ):
            raise BootstrapError("source snapshot differs")
        if provenance.get("producer_lineage") != EXPECTED_PRODUCER_LINEAGE:
            raise BootstrapError("producer lineage differs")

    if provenance.get("fixed_point_result") != "pass":
        raise BootstrapError("seed lacks passing fixed-point provenance")
    expected_fixed_point_command = (
        EXPECTED_WINDOWS_FIXED_POINT_COMMAND
        if is_windows_seed
        else EXPECTED_LINUX_FIXED_POINT_COMMAND
    )
    if provenance.get("fixed_point_command") != expected_fixed_point_command:
        raise BootstrapError("fixed-point command differs")

    if not is_windows_seed:
        plan = _require_object(manifest.get("build_plan"), "build_plan")
        if type(plan.get("workers")) is not int:
            raise BootstrapError("build plan workers type differs")
        expected_plan_digest = manifest.get("build_plan_sha256")
        if (
            not isinstance(expected_plan_digest, str)
            or re.fullmatch(r"[0-9a-f]{64}", expected_plan_digest) is None
        ):
            raise BootstrapError("build plan SHA-256 is invalid")
        if _build_plan_sha256(plan) != expected_plan_digest:
            raise BootstrapError("build plan SHA-256 differs")
        if promoted and expected_plan_digest != PROMOTED_LINUX_PLAN_SHA256:
            raise BootstrapError("promoted build plan SHA-256 differs")
        _validate_build_plan(manifest, promoted=promoted)
    tool_names = CANDIDATE_TOOL_NAMES if promoted else TOOL_NAMES
    artifacts = _require_list(manifest.get("artifacts"), "artifacts")
    if len(artifacts) != len(tool_names):
        raise BootstrapError(
            "manifest must contain "
            f"{'six' if promoted else 'five'} tool artifacts"
        )
    captured_artifacts: dict[str, bytes] = {}
    for index, raw_artifact in enumerate(artifacts):
        artifact = _require_object(raw_artifact, f"artifacts[{index}]")
        _require_exact_keys(
            artifact,
            {"file", "name", "producer", "sha256", "size"},
            f"artifact {index}",
        )
        name = artifact.get("name")
        file_name = artifact.get("file")
        size = artifact.get("size")
        digest = artifact.get("sha256")
        if not isinstance(name, str) or name not in tool_names:
            raise BootstrapError(f"artifact {index} has an unknown tool name")
        if name in captured_artifacts:
            raise BootstrapError(f"tool artifact is duplicated: {name}")
        expected_file_name = f"{name}{'.exe' if is_windows_seed else '.elf'}"
        if (
            not isinstance(file_name, str)
            or Path(file_name).name != file_name
            or file_name != expected_file_name
        ):
            raise BootstrapError(f"artifact path is invalid: {name}")
        if not isinstance(size, int) or isinstance(size, bool) or size <= 0:
            raise BootstrapError(f"artifact size is invalid: {name}")
        if (
            not isinstance(digest, str)
            or re.fullmatch(r"[0-9a-f]{64}", digest) is None
        ):
            raise BootstrapError(f"artifact SHA-256 is invalid: {name}")
        producer = artifact.get("producer")
        if not isinstance(producer, bool):
            raise BootstrapError(
                f"artifact producer role type is invalid: {name}"
            )
        if producer != (name in PRODUCER_NAMES):
            raise BootstrapError(f"artifact producer role differs: {name}")
        if promoted:
            promoted_identities = (
                PROMOTED_WINDOWS_ARTIFACT_IDENTITIES
                if is_windows_seed
                else PROMOTED_LINUX_ARTIFACT_IDENTITIES
            )
            promoted_size, promoted_digest = promoted_identities[name]
            if size != promoted_size:
                raise BootstrapError(
                    f"promoted artifact size differs: {name}"
                )
            if digest != promoted_digest:
                raise BootstrapError(
                    f"promoted artifact SHA-256 differs: {name}"
                )
        data = read_artifact(name, file_name)
        actual_size = len(data)
        if actual_size != size:
            raise BootstrapError(
                f"size differs for {file_name}: expected {size}, "
                f"found {actual_size}"
            )
        actual_digest = hashlib.sha256(data).hexdigest()
        if actual_digest != digest:
            raise BootstrapError(f"SHA-256 differs for {file_name}")
        if is_windows_seed:
            imports = (
                _promoted_windows_imports(
                    name, provenance["native_build_plan_sha256"],
                    provenance["source_input_count"],
                )
                if promoted
                else (
                    WINDOWS_LINKER_SEED_IMPORTS
                    if name == "cupidld"
                    else WINDOWS_TOOL_SEED_IMPORTS
                )
            )
            _validate_static_i386_pe32_bytes(
                data,
                file_name,
                int(EXPECTED_WINDOWS_TARGET["entry"]),
                imports,
            )
        else:
            _validate_static_i386_elf_bytes(
                data, file_name, int(EXPECTED_TARGET["entry"])
            )
        captured_artifacts[name] = data
    if set(captured_artifacts) != set(tool_names):
        raise BootstrapError("manifest tool set differs")
    return captured_artifacts


def verify_captured_seed_manifest(
    manifest_bytes: bytes, artifacts: Mapping[str, bytes]
) -> dict[str, object]:
    """Verify captured seed bytes. The caller retains and rechecks the live inputs."""
    try:
        manifest = _decode_seed_manifest(manifest_bytes)
    except (UnicodeError, json.JSONDecodeError) as error:
        raise BootstrapError(f"cannot read captured seed manifest: {error}") from error

    def read_artifact(_name: str, file_name: str) -> bytes:
        data = artifacts.get(file_name)
        if not isinstance(data, bytes):
            raise BootstrapError(f"captured seed artifact is unavailable: {file_name}")
        return data

    _verify_seed_manifest_data(manifest, read_artifact)
    if set(artifacts) != {row["file"] for row in manifest["artifacts"]}:
        raise BootstrapError("captured seed artifact inventory differs")
    return manifest


def _load_seed_inputs(
    manifest_path: Path,
    snapshot_directory: Path | None,
) -> SeedInputs:
    manifest, encoded_manifest = _read_manifest_capture(manifest_path)
    seed_directory = manifest_path.parent.resolve()

    def read_artifact(name: str, file_name: str) -> bytes:
        path = seed_directory / file_name
        if path.is_symlink():
            raise BootstrapError(f"seed artifact may not be a symlink: {name}")
        try:
            data = path.read_bytes()
        except OSError as error:
            raise BootstrapError(
                f"cannot read seed artifact {file_name}: {error}"
            ) from error
        if not path.is_file():
            raise BootstrapError(f"seed artifact is not a file: {name}")
        return data

    captured_artifacts = _verify_seed_manifest_data(manifest, read_artifact)
    tools = {}
    for row in manifest["artifacts"]:
        name, file_name = row["name"], row["file"]
        path = seed_directory / file_name
        if snapshot_directory is not None:
            path = snapshot_directory / file_name
            path.write_bytes(captured_artifacts[name])
            path.chmod(0o700)
            if path.stat().st_size != row["size"] or _sha256(path) != row["sha256"]:
                raise BootstrapError(f"frozen seed artifact differs: {file_name}")
        tools[name] = path

    is_windows_seed = manifest["schema"] in (WINDOWS_SEED_SCHEMA, PROMOTED_WINDOWS_SEED_SCHEMA)
    seed_suffix = ".exe" if is_windows_seed else ".elf"
    actual_seed_files = {
        path.name for path in seed_directory.iterdir()
        if path.suffix.casefold() == seed_suffix
    }
    if actual_seed_files != {row["file"] for row in manifest["artifacts"]}:
        format_name = "PE32" if is_windows_seed else "ELF"
        raise BootstrapError(f"seed directory contains an unlisted {format_name} file")
    return SeedInputs(
        manifest=manifest,
        manifest_bytes=encoded_manifest,
        manifest_sha256=hashlib.sha256(encoded_manifest).hexdigest(),
        live_manifest_path=manifest_path.absolute(),
        artifact_bytes=tuple(
            (name, captured_artifacts[name]) for name in tools
        ),
        tools=tools,
    )


def verify_seed_inputs(manifest_path: Path) -> SeedInputs:
    """Verify one captured manifest and its listed seed tools."""
    return _load_seed_inputs(manifest_path, None)


def verify_seed_manifest(manifest_path: Path) -> dict[str, Path]:
    return verify_seed_inputs(manifest_path).tools


def freeze_seed_inputs(
    manifest_path: Path,
    snapshot_directory: Path,
) -> SeedInputs:
    if snapshot_directory.is_symlink():
        raise BootstrapError("frozen seed directory may not be a symlink")
    if snapshot_directory.exists():
        if not snapshot_directory.is_dir():
            raise BootstrapError("frozen seed path is not a directory")
        if any(snapshot_directory.iterdir()):
            raise BootstrapError("frozen seed directory is not empty")
    else:
        snapshot_directory.mkdir(mode=0o700)
    snapshot_directory.chmod(0o700)
    return _load_seed_inputs(manifest_path, snapshot_directory)


def require_live_seed_inputs(*seed_inputs: SeedInputs) -> None:
    """Require each live seed cohort to match its frozen capture."""
    for captured in seed_inputs:
        manifest_path = captured.live_manifest_path
        try:
            manifest_bytes = manifest_path.read_bytes()
        except OSError:
            manifest_bytes = b""
        manifest_changed = (
            manifest_path.is_symlink()
            or not manifest_path.is_file()
            or manifest_bytes != captured.manifest_bytes
        )

        changed_artifacts: list[str] = []
        for tool_name, expected_bytes in captured.artifact_bytes:
            file_name = captured.tools[tool_name].name
            live_path = manifest_path.parent / file_name
            try:
                live_bytes = live_path.read_bytes()
            except OSError:
                live_bytes = b""
            if (
                live_path.is_symlink()
                or not live_path.is_file()
                or live_bytes != expected_bytes
            ):
                changed_artifacts.append(file_name)

        if manifest_changed:
            raise BootstrapError(
                "checked seed manifest changed during bootstrap: "
                f"{manifest_path.name}"
            )
        if changed_artifacts:
            raise BootstrapError(
                "checked seed artifact changed during bootstrap: "
                f"{changed_artifacts[0]}"
            )


def _compare_seed_with_stage_two(
    seed_inputs: SeedInputs, stage_two: Stage
) -> dict[str, bool]:
    captured_artifacts = dict(seed_inputs.artifact_bytes)
    return {
        name: captured_artifacts[name] == stage_two.tools[name].read_bytes()
        for name in seed_inputs.tools
    }


def run_seed_tool(
    manifest_path: Path,
    working_directory: Path,
    tool_name: str,
    arguments: Sequence[str | Path],
    *,
    timeout: int = 300,
    frozen_seed: SeedInputs | None = None,
    runner: ToolRunner | None = None,
) -> subprocess.CompletedProcess[str]:
    """Run one checked-seed tool from a new or caller-owned frozen capture."""
    if tool_name not in CANDIDATE_TOOL_NAMES:
        raise BootstrapError(
            f"checked seed has no tool named {tool_name}"
        )
    if timeout <= 0:
        raise BootstrapError("tool timeout must be positive")
    try:
        root = working_directory.resolve(strict=True)
    except OSError as error:
        raise BootstrapError(
            f"tool working directory cannot be resolved: "
            f"{working_directory}: {error}"
        ) from error
    if not root.is_dir():
        raise BootstrapError(
            f"tool working directory is not a directory: {root}"
        )

    display_name = TOOL_DISPLAY_NAMES[tool_name]

    def run_frozen(seed_inputs: SeedInputs) -> subprocess.CompletedProcess[str]:
        try:
            executable = seed_inputs.tools[tool_name]
        except KeyError as error:
            raise BootstrapError(
                f"frozen seed has no tool named {tool_name}"
            ) from error
        active_runner = runner if runner is not None else ToolRunner(root)
        try:
            result = active_runner.run(executable, arguments, timeout)
        except subprocess.TimeoutExpired as error:
            unit = "second" if timeout == 1 else "seconds"
            raise BootstrapError(
                f"{display_name} timed out after {timeout} {unit}"
            ) from error
        except OSError as error:
            raise BootstrapError(
                f"{display_name} could not run: {error}"
            ) from error
        try:
            live_seed = _load_seed_inputs(manifest_path, None)
        except BootstrapError as error:
            raise BootstrapError(
                f"checked seed inputs changed while "
                f"{display_name} ran: {error}"
            ) from error
        if live_seed.manifest_sha256 != seed_inputs.manifest_sha256:
            raise BootstrapError(
                f"checked seed inputs changed while {display_name} ran: "
                "manifest content differs"
            )
        return result

    if frozen_seed is not None:
        return run_frozen(frozen_seed)
    with tempfile.TemporaryDirectory(
        prefix=f"cupid-{tool_name}-seed-"
    ) as temporary:
        return run_frozen(
            freeze_seed_inputs(
                manifest_path,
                Path(temporary),
            )
        )


def _compiler_stage_sources(
    raw_sources: list[object], raw_links: dict[str, object],
    assembly_names: Sequence[str],
) -> tuple[list[object], list[object]]:
    sources = [_require_object(row, "build source") for row in raw_sources]
    names = [str(row["name"]) for row in sources]
    if len(names) != len(set(names)):
        raise BootstrapError("build plan repeats a C source name")
    compiler_order = [str(name) for name in _require_list(
        raw_links.get("cupidc"), "build_plan.links.cupidc")]
    unknown = set(compiler_order) - set(names) - set(assembly_names)
    if unknown:
        raise BootstrapError("compiler link names unknown objects: " + ", ".join(sorted(unknown)))
    compiler_names = set(compiler_order) & set(names)
    return ([row for row in sources if str(row["name"]) in compiler_names],
            [row for row in sources if str(row["name"]) not in compiler_names])


def _sdk_generation_request(
    producers: dict[str, Path],
    plan: dict[str, object],
    compiler_sources: list[object],
    peer_sources: list[object],
) -> tuple[Path, bytes]:
    """Encode the approved Linux plan for the private native generation worker."""
    if _build_plan_sha256(plan) not in (CUPIDBUILD_SDK_LINUX_PLAN_SHA256, CHECKOUT_SDK_PLAN_SHA256):
        raise BootstrapError("native SDK generation requires the checked Linux SDK plan")
    order = ("cupidc", "cupidasm", "cupidld", "cupiddis")
    producer_root = producers[order[0]].parent
    payload = bytearray(b"CUPGEN1\n")
    for name in order:
        producer = producers[name]
        if producer.parent != producer_root or producer.name != f"{name}.elf":
            raise BootstrapError("native SDK generation producers must share a stage directory")
        payload.extend(bytes.fromhex(_sha256(producer)))
    payload.extend(struct.pack("<I", int(plan["workers"])))
    links = _require_object(plan["links"], "build_plan.links")

    def compile_jobs(sources):
        jobs = []
        for raw in sources:
            row = _require_object(raw, "SDK generation source")
            jobs.append((f'{row["name"]}.o', int(row["gnu_extensions"]), (row["path"],)))
        return jobs

    def link_job(name):
        objects = _require_list(links[name], f"build_plan.links.{name}")
        return f"{name}.elf", 0, tuple(f"{role}.o" for role in objects)

    phases = (
        compile_jobs(compiler_sources),
        [("start.o", 0, (str(plan["startup"]).removeprefix("/"),))],
        [link_job("cupidc")],
        compile_jobs(peer_sources),
        [link_job(name) for name in CANDIDATE_TOOL_NAMES if name != "cupidc"],
    )
    for jobs in phases:
        payload.extend(struct.pack("<I", len(jobs)))
        for output, gnu, inputs in jobs:
            output_bytes = output.encode("ascii") + b"\0"
            payload.extend(struct.pack("<I", len(output_bytes)))
            payload.extend(output_bytes)
            payload.extend(struct.pack("<II", gnu, len(inputs)))
            for logical in inputs:
                input_bytes = logical.encode("ascii") + b"\0"
                payload.extend(struct.pack("<I", len(input_bytes)))
                payload.extend(input_bytes)
    return producer_root, bytes(payload)


def _build_native_sdk_generation(
    runner: ToolRunner,
    worker: Path,
    source_root: Path,
    stage_directory: Path,
    producers: dict[str, Path],
    plan: dict[str, object],
    stage_name: str,
    compiler_sources: list[object],
    peer_sources: list[object],
) -> Stage:
    producer_root, payload = _sdk_generation_request(producers, plan, compiler_sources, peer_sources)
    if worker != producer_root / "cupidbuild.elf":
        raise BootstrapError("native SDK scheduler must come from the producer generation")
    request_path = stage_directory.with_suffix(".request")
    with request_path.open("xb") as stream:
        stream.write(payload)
    _run_clean(
        runner, worker,
        ("sdk-generation", source_root, producer_root, stage_directory.name,
         request_path.name, hashlib.sha256(payload).hexdigest()),
        f"{stage_name} CupidBuild for the hosted tool generation", 12600,
    )
    names = [str(_require_object(row, "SDK generation source")["name"])
             for row in (*compiler_sources, *peer_sources)]
    objects = {name: stage_directory / f"{name}.o" for name in (*names, "start")}
    tools = {name: stage_directory / f"{name}.elf" for name in CANDIDATE_TOOL_NAMES}
    expected_paths = set(objects.values()) | set(tools.values())
    if set(stage_directory.iterdir()) != expected_paths or any(
        path.is_symlink() or not path.is_file() for path in expected_paths
    ):
        raise BootstrapError(f"{stage_name} native SDK output inventory differs")
    for path in objects.values():
        _validate_i386_relocatable(path)
    for path in tools.values():
        _validate_static_i386_elf(path, int(EXPECTED_TARGET["entry"]))
    return Stage(objects=objects, tools=tools)


def _sdk_generation_worker(
    runner: ToolRunner, producers: dict[str, Path], plan: dict[str, object],
) -> Path | None:
    worker = producers.get("cupidbuild")
    if worker is None or _build_plan_sha256(plan) not in (CUPIDBUILD_SDK_LINUX_PLAN_SHA256, CHECKOUT_SDK_PLAN_SHA256):
        return None
    return _sdk_generation_protocol_worker(runner, worker, "CUPGEN1\n")


def _sdk_generation_protocol_worker(runner: ToolRunner, worker: Path, protocol: str) -> Path | None:
    try:
        probe = runner.run(worker, ("sdk-generation", "--protocol"), 30)
    except (OSError, subprocess.TimeoutExpired) as error:
        raise BootstrapError(f"could not check the CupidBuild SDK generation protocol: {error}") from error
    if (probe.returncode, probe.stdout, probe.stderr) == (0, protocol, ""):
        return worker
    if (probe.returncode == 2 and probe.stdout == ""
            and probe.stderr.startswith("usage: cupidbuild assemble-cupidasm-object ")):
        return None
    raise BootstrapError("CupidBuild returned an unexpected SDK generation protocol response")


def _build_stage(
    runner: ToolRunner,
    source_root: Path,
    stage_directory: Path,
    producers: dict[str, Path],
    plan: dict[str, object],
    stage_name: str,
) -> Stage:
    stage_directory.mkdir()
    raw_sources = _require_list(plan.get("sources"), "build_plan.sources")
    raw_links = _require_object(plan.get("links"), "build_plan.links")
    tool_names = _plan_tool_names(raw_links, "build plan")
    sdk_verifier = CUPIDBUILD_SDK_SOURCE_NAME in _require_list(
        raw_links.get("cupidbuild", []), "build_plan.links.cupidbuild"
    )
    compiler_sources, peer_sources = _compiler_stage_sources(raw_sources, raw_links, ("start",))
    generation_worker = _sdk_generation_worker(runner, producers, plan)
    if generation_worker is not None:
        return _build_native_sdk_generation(
            runner, generation_worker, source_root, stage_directory,
            producers, plan, stage_name, compiler_sources, peer_sources,
        )
    compiler = producers["cupidc"]
    include_arguments = [
        str(argument)
        for argument in _require_list(
            plan.get("include_arguments"),
            "build_plan.include_arguments",
        )
    ]

    def compile_source(raw_source: object) -> tuple[str, Path]:
        source = _require_object(raw_source, "build source")
        name = str(source["name"])
        logical_source = str(source["path"])
        object_path = stage_directory / f"{name}.o"
        arguments: list[str | Path] = [
            "--root",
            source_root,
            "-c",
            logical_source,
            *include_arguments,
        ]
        if source["gnu_extensions"]:
            arguments.append("--gnu")
        for definition in _sdk_verifier_definitions(name, sdk_verifier):
            arguments.extend(("-D", definition))
        arguments.extend(
            ["-o", _logical_path(source_root, object_path)]
        )
        _run_clean(
            runner,
            compiler,
            arguments,
            f"{stage_name} CupidC for {logical_source}",
            360,
        )
        _validate_i386_relocatable(object_path)
        _certify_relocatable_code_anchors(
            runner,
            producers["cupiddis"],
            object_path,
            f"{stage_name} CupidC for {logical_source}",
        )
        return name, object_path

    workers = int(plan["workers"])
    with ThreadPoolExecutor(max_workers=workers) as executor:
        compiled = list(executor.map(compile_source, compiler_sources))
    objects = dict(compiled)

    startup_logical = str(plan["startup"])
    startup_source = source_root / startup_logical.lstrip("/")
    startup_object = stage_directory / "start.o"
    _run_clean(
        runner,
        producers["cupidasm"],
        [
            "-f",
            "elf32",
            startup_source,
            "-o",
            startup_object,
        ],
        f"{stage_name} CupidASM startup",
        120,
    )
    _validate_i386_relocatable(startup_object)
    _certify_relocatable_code_anchors(
        runner,
        producers["cupiddis"],
        startup_object,
        f"{stage_name} startup",
    )
    objects["start"] = startup_object

    def link_tool(tool_name: str) -> Path:
        order = [
            str(name)
            for name in _require_list(
                raw_links.get(tool_name),
                f"build_plan.links.{tool_name}",
            )
        ]
        executable = stage_directory / f"{tool_name}.elf"
        _run_clean(
            runner,
            producers["cupidld"],
            [
                "-m",
                "elf_i386",
                "--text-address",
                "0x08048000",
                "--entry",
                "_start",
                "-o",
                executable,
                *[objects[name] for name in order],
            ],
            f"{stage_name} CupidLD for {tool_name}",
            180,
        )
        _validate_static_i386_elf(
            executable, int(EXPECTED_TARGET["entry"])
        )
        return executable

    compiler = link_tool("cupidc")
    tools = {"cupidc": compiler}
    with ThreadPoolExecutor(max_workers=workers) as executor:
        objects.update(executor.map(compile_source, peer_sources))
    for tool_name in tool_names:
        if tool_name != "cupidc":
            tools[tool_name] = link_tool(tool_name)
    return Stage(objects=objects, tools={name: tools[name] for name in tool_names})


def _windows_imports(
    tool_name: str,
) -> tuple[tuple[str, tuple[str, ...]], ...]:
    if tool_name == "cupidbuild":
        return WINDOWS_CUPIDBUILD_IMPORTS
    if tool_name in ("cupidasm", "cupidld"):
        return WINDOWS_LINKER_IMPORTS
    return WINDOWS_TOOL_IMPORTS


def _windows_utf8_imports(
    tool_name: str, *, long_paths: bool = False, user_link_aliases: bool = False,
) -> tuple[tuple[str, tuple[str, ...]], ...]:
    """Return a selected exact wide-API profile; installed profiles stay explicit."""
    if type(long_paths) is not bool:
        raise BootstrapError("Windows long-path import selection must be Boolean")
    if type(user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link import selection must be Boolean")
    if tool_name not in ("cupidc", "cupidasm", "cupiddis", "cupidobj", "cupidld", "cupidbuild"):
        raise BootstrapError(f"unknown Windows UTF-8 tool role: {tool_name}")
    replacements = {
        name + "A": name + "W"
        for name in (
            "GetCommandLine", "CreateFile", "DeleteFile", "GetCurrentDirectory",
            "GetFullPathName", "MoveFileEx", "CreateProcess", "CreateDirectory",
            "RemoveDirectory", "GetFileAttributes", "FindFirstFile", "FindNextFile",
        )
    }
    return tuple(
        (library, tuple(sorted(
            [replacements.get(name, name) for name in names]
            + (["SetLastError"] if library == "KERNEL32.dll" else [])
            + (["GetFullPathNameW"] if long_paths and library == "KERNEL32.dll"
               and "GetFullPathNameA" not in names else [])
            + (["GetFinalPathNameByHandleW"] if user_link_aliases and
               tool_name == "cupidbuild" and library == "KERNEL32.dll" else [])
        )))
        for library, names in _windows_imports(tool_name)
    )


def _promoted_windows_imports(
    tool_name: str, plan_sha256: str, source_input_count: int,
) -> tuple[tuple[str, tuple[str, ...]], ...]:
    """Select one exact promoted profile after pinned provenance validation."""
    if tool_name not in CANDIDATE_TOOL_NAMES:
        raise BootstrapError(f"unknown promoted Windows tool role: {tool_name}")
    if type(source_input_count) is not int:
        raise BootstrapError("promoted Windows import profile differs")
    profile = (plan_sha256, source_input_count)
    if profile == (WINDOWS_GENERATION_PLAN_SHA256, 144):
        return _windows_profile_imports(tool_name, utf8=True, long_paths=True,
            user_link_aliases=True, observer_workers=True, generation_scheduler=True)
    owner_profiles = {
        ('0bf4abe248c229212b59293572a8437fc7fda357a642c550e334189a1be4332b', 108): (False, False, False),
        ('17664a10f3d08b88d57a0be8d2824859faa8cbc3503fcd9bae73a60e6b857ca1', 112): (True, False, False),
        ('f6465323611c509813922af67c31282fb30da97c0fd1c808118127656e8f9353', 113): (True, True, False),
        ('f5a6202d1bd694b062d3c70552441e833a0c6bdc4afde753e82c62797454f641', 113): (True, False, True),
        ('edf91edb181c104e9762ac7f68c4636b5da153ac43e24f1d4dc941424f96e63c', 114): (True, True, True),
        ('edf91edb181c104e9762ac7f68c4636b5da153ac43e24f1d4dc941424f96e63c', 124): (True, True, True),
        ('edf91edb181c104e9762ac7f68c4636b5da153ac43e24f1d4dc941424f96e63c', 141): (True, True, True),
        ('ba41c3e9ff0e2bf3845936d6ab7f1298b972b95a0dc0b2d7848b2ac97f0a8e2a', 140): (True, False, False),
        ('2f33d61360839ba2a5302813d68bacf9e780a3d1692a7c0f7349a9b0e4e5e9fd', 141): (True, True, False),
        ('d86c55bc2f0fcd6361d190ba9e9959d8c603ce54e7aa0d77792e768dfabc1a16', 141): (True, False, True),
        ('3b7a9ab2b7b4cef021dbe31894955c44f8f798085e2023696b3d3f82bf37926a', 142): (True, True, True),
    }
    if profile in owner_profiles:
        utf8, long_paths, aliases = owner_profiles[profile]
        return _windows_profile_imports(tool_name, utf8=utf8, long_paths=long_paths,
            user_link_aliases=aliases, observer_workers=True)
    if profile in (("70158fd9780990ec0cd0ed1c4da1af9f22f8acbcb483324693fd46c2362177b9", 66),
                   ("0787562d0768485fa614c941fc79a7c6e329c64b6956261cca945a95c2ef9f56", 85),
                   ("5633a265a4076d8a544621735795dae2baf9b28653c6a5e4b6fa6d8ec37c3dc7", 92)):
        return _windows_imports(tool_name)
    if profile in (
        ("a31575236059b77a47bb58c79072754258c4762d30105319c451e407b7353f99", 73),
        ("6aba99be40f915aa2adcb92ecb8341bef6f4a8a290e275fe47823ad380bd3748", 76),
        ("be18b62e78d8259d1586ca20450eadb4901d8a36f26fdc7982db0b3d1aba5224", 80),
        ("e3bb4c45bb7633d95b205dcbab6405bb569b4cc71965a2eb52b8dfc78e370e18", 90),
        ("b84cf24ca21c5024c0ccda5bc470a4c6f97f2bb1073b846381dceec6413239ba", 97),
    ):
        return _windows_utf8_imports(tool_name)
    if profile in (("5647e926c96a50be0d5c7089a04ac3259e5e8c00ad9a32b50d0a78f11c16e3cc", 77),
                   ("e9efefe58f1d105bbc30874cc8d627a96b2acc2de85a5205fddad99ab159ab11", 81),
                   ("5f6a59e696fb7edafdc5dda0b0cc67aa06550556a39816f27081b5a41a81adfc", 91),
                   ("4e05c478b4628fc71aadc9ab2d2ac564abdc537402f4b713fe6d02c746ed18d5", 98)):
        return _windows_utf8_imports(tool_name, long_paths=True)
    if profile in (("79241fcdd8784952cf9e1e74907ac817dc83e24429c5625d3424a889c2753d70", 77),
                   ("f3132b33a0945a6d15484a39c853716468dec96b4d158c4cc550161286092a16", 81),
                   ("d04c045db6492070389894c81364d5a6eada0ee135373f9d2ea1954386aaeb88", 91),
                   ("6023235b95ec568a107b163b2e107dc5979d9dc0d8a811f2bf605baa26d79bf5", 98)):
        return _windows_utf8_imports(tool_name, user_link_aliases=True)
    if profile in (("2dc92702e1e6e823b0c43fd48427d66bd021563925fe2b8b418451206768f8ff", 78),
                   ("1a348ed367f047ac4a67dfc4e819155c0c96e66be19ff216b06d19db3efbe188", 82),
                   ("0dfd1982dc1cd7c9d625c4c0546fc20f13fe3c9ae4dc8cbcf8835ff2e6b4e12d", 92),
                   ("754895566b00e6e53b045a1414e7b734872f04d4f0c84d62e3dfcf8dd9bc57ab", 99)):
        return _windows_utf8_imports(tool_name, long_paths=True, user_link_aliases=True)
    raise BootstrapError("promoted Windows import profile differs")


def _windows_profile_imports(tool_name: str, *, utf8: bool = False,
    long_paths: bool = False, user_link_aliases: bool = False,
    observer_workers: bool = False,
    generation_scheduler: bool = False) -> tuple[tuple[str, tuple[str, ...]], ...]:
    if long_paths and not utf8:
        raise BootstrapError("Windows long-path imports require UTF-8")
    if type(user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link import selection must be Boolean")
    if user_link_aliases and not utf8:
        raise BootstrapError("Windows user-link imports require UTF-8")
    if type(observer_workers) is not bool:
        raise BootstrapError("Windows observer-worker import selection must be Boolean")
    imports = _windows_utf8_imports(tool_name, long_paths=long_paths,
        user_link_aliases=user_link_aliases) if utf8 else _windows_imports(tool_name)
    if generation_scheduler and not (utf8 and long_paths and user_link_aliases and observer_workers):
        raise BootstrapError("Windows generation scheduler requires the long-path SDK profile")
    if observer_workers and tool_name == "cupidbuild":
        worker_imports = ("CreateThread", "GetTickCount64", "Sleep") if generation_scheduler else ("CreateThread",)
        imports = tuple((library, tuple(sorted((*procedures, *worker_imports)))
                         if library == "KERNEL32.dll" else procedures)
                        for library, procedures in imports)
    return imports


def _windows_import_selectors(tool_name: str, *, utf8: bool = False,
    long_paths: bool = False, user_link_aliases: bool = False,
    observer_workers: bool = False, generation_scheduler: bool = False) -> tuple[str, ...]:
    imports = _windows_profile_imports(tool_name, utf8=utf8, long_paths=long_paths,
        user_link_aliases=user_link_aliases, observer_workers=observer_workers,
        generation_scheduler=generation_scheduler)
    return tuple(
        f"__imp_{procedure}={library}:{procedure}"
        for library, procedures in imports
        for procedure in procedures
    )


def _windows_build_plan(
    linux_plan: dict[str, object],
    *,
    utf8: bool = False,
    long_paths: bool = False,
    user_link_aliases: bool = False,
    observer_workers: bool = False,
) -> dict[str, object]:
    if type(long_paths) is not bool or (long_paths and not utf8):
        raise BootstrapError("Windows long-path plan requires Boolean UTF-8 selection")
    if type(utf8) is not bool:
        raise BootstrapError("Windows UTF-8 plan selection must be Boolean")
    if type(user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link plan selection must be Boolean")
    if user_link_aliases and not utf8:
        raise BootstrapError("Windows user-link plan requires UTF-8")
    if type(observer_workers) is not bool:
        raise BootstrapError("Windows observer-worker plan selection must be Boolean")
    raw_sources = _require_list(
        linux_plan.get("sources"), "build_plan.sources"
    )
    raw_links = _require_object(linux_plan.get("links"), "build_plan.links")
    tool_names = _plan_tool_names(raw_links, "Linux build plan")
    sdk_verifier = CUPIDBUILD_SDK_SOURCE_NAME in _require_list(
        raw_links.get("cupidbuild", []), "build_plan.links.cupidbuild"
    )
    generation_scheduler = _windows_generation_enabled(linux_plan, utf8, long_paths,
                                                        user_link_aliases, observer_workers)
    sources: list[dict[str, object]] = []
    source_names: set[str] = set()
    for raw_source in raw_sources:
        source = _require_object(raw_source, "build source")
        name = str(source["name"])
        if name in source_names:
            raise BootstrapError(
                f"Linux build plan repeats a source name: {name}"
            )
        if name in ("publication_runtime", "long_path_start", "final_path_start", "observer_thread",
                    "generation_clock", "windows_utf8",
                    "windows_utf8_publication", "windows_utf8_build"):
            raise BootstrapError(
                "Linux build plan uses the reserved Windows source name: "
                f"{name}"
            )
        source_names.add(name)
        if name == "path_encoding" and source != {
                "name": "path_encoding", "path": "/toolchain/path_encoding.cc", "gnu_extensions": False}:
            raise BootstrapError("Linux build plan uses the reserved Windows source name: path_encoding")
        path = str(source["path"])
        gnu_extensions = bool(source["gnu_extensions"])
        if name == "runtime":
            path = "/toolchain/hosted/i386-windows/runtime.cc"
            gnu_extensions = True
        sources.append(
            {
                "definitions": [
                    *(["_WIN32=1"] if name in WINDOWS_COMPILE_DEFINES else []),
                    *_sdk_verifier_definitions(name, sdk_verifier),
                    *(["CUPIDBUILD_WINDOWS_GENERATION=1"] if generation_scheduler and name == "cupidbuild" else []),
                ],
                "gnu_extensions": gnu_extensions,
                "name": name,
                "path": path,
            }
        )
        if utf8 and name == "runtime":
            sources[-1]["definitions"].append("CUPID_WINDOWS_UTF8=1")
    sources.append(
        {
            "definitions": ["_WIN32=1"],
            "gnu_extensions": False,
            "name": "publication_runtime",
            "path": (
                "/toolchain/hosted/i386-windows/"
                "publication_runtime.cc"
            ),
        }
    )
    if "runtime" not in source_names:
        raise BootstrapError("Linux build plan omits its runtime source")

    if utf8:
        if "path_encoding" not in source_names:
            sources.append({"definitions": [], "gnu_extensions": False,
                            "name": "path_encoding", "path": "/toolchain/path_encoding.cc"})
        for name, definitions in (
            ("windows_utf8", []),
            ("windows_utf8_publication", ["CUPID_WINDOWS_PUBLICATION=1"]),
            ("windows_utf8_build", ["CUPID_WINDOWS_BUILD=1"]),
        ):
            sources.append({
                "definitions": ["_WIN32=1", *definitions,
                                *(["CUPID_WINDOWS_LONG_PATHS=1"] if long_paths else [])],
                "gnu_extensions": True,
                "name": name, "path": "/toolchain/hosted/i386-windows/windows_utf8.cc",
            })

    if user_link_aliases and "cupidbuild" not in tool_names:
        raise BootstrapError("Windows user-link plan requires CupidBuild")
    if observer_workers and "cupidbuild" not in tool_names:
        raise BootstrapError("Windows observer-worker plan requires CupidBuild")
    known_linux_objects = {"start", *source_names}
    links: dict[str, list[str]] = {}
    for tool_name in tool_names:
        linux_order = [
            str(name)
            for name in _require_list(
                raw_links.get(tool_name),
                f"build_plan.links.{tool_name}",
            )
        ]
        for name in linux_order:
            if name not in known_linux_objects:
                raise BootstrapError(
                    "Linux build plan links an unknown object: "
                    f"{tool_name}: {name}"
                )
        if linux_order.count("start") != 1:
            raise BootstrapError(
                f"Linux build plan must link one startup: {tool_name}"
            )
        if linux_order.count("runtime") != 1:
            raise BootstrapError(
                f"Linux build plan must link one runtime: {tool_name}"
            )
        native_order = list(linux_order)
        if tool_name in ("cupidasm", "cupidld"):
            native_order.insert(
                native_order.index("start") + 1,
                "publication_start",
            )
            native_order.insert(
                native_order.index("runtime"),
                "publication_runtime",
            )
        elif tool_name == "cupidbuild":
            native_order.insert(
                native_order.index("start") + 1,
                "publication_start",
            )
            native_order.insert(
                native_order.index("publication_start") + 1,
                "cupidbuild_start",
            )
            native_order.insert(
                native_order.index("runtime"),
                "publication_runtime",
            )
        if utf8:
            adapter = ("windows_utf8_build" if tool_name == "cupidbuild" else
                       "windows_utf8_publication" if tool_name in ("cupidasm", "cupidld")
                       else "windows_utf8")
            if "path_encoding" not in native_order:
                native_order.append("path_encoding")
            native_order.append(adapter)
            if long_paths and tool_name not in ("cupidbuild", "cupidasm", "cupidld"):
                native_order.insert(1, "long_path_start")
        if user_link_aliases and tool_name == "cupidbuild":
            native_order.insert(native_order.index("cupidbuild_start") + 1, "final_path_start")
        if observer_workers and tool_name == "cupidbuild":
            native_order.insert(native_order.index("cupidbuild_start") + 1, "observer_thread")
        if generation_scheduler and tool_name == "cupidbuild":
            native_order.insert(native_order.index("observer_thread") + 1, "generation_clock")
        links[tool_name] = native_order

    include_arguments = [
        str(argument)
        for argument in _require_list(
            linux_plan.get("include_arguments"),
            "build_plan.include_arguments",
        )
    ]
    assembly_sources = [
        {
            "name": "start",
            "path": (
                "/toolchain/hosted/i386-windows/tool_start.asm"
            ),
        },
        {
            "name": "publication_start",
            "path": (
                "/toolchain/hosted/i386-windows/"
                "publication_start.asm"
            ),
        },
    ]
    if "cupidbuild" in tool_names:
        assembly_sources.append(
            {
                "name": "cupidbuild_start",
                "path": (
                    "/toolchain/hosted/i386-windows/"
                    "cupidbuild_start.asm"
                ),
            }
        )
    if utf8:
        for assembly_source in assembly_sources:
            path = str(assembly_source["path"])
            parent, filename = path.rsplit("/", 1)
            assembly_source["path"] = parent + "/utf8_" + filename
    if long_paths:
        assembly_sources.append({"name": "long_path_start",
            "path": "/toolchain/hosted/i386-windows/utf8_long_path_start.asm"})
    if user_link_aliases:
        assembly_sources.append({"name": "final_path_start",
            "path": "/toolchain/hosted/i386-windows/final_path_start.asm"})
    if observer_workers:
        assembly_sources.append({"name": "observer_thread",
            "path": "/toolchain/hosted/i386-windows/observer_thread.asm"})
    if generation_scheduler:
        assembly_sources.append({"name": "generation_clock",
            "path": "/toolchain/hosted/i386-windows/generation_clock.asm"})
    return {
        "assembly_sources": assembly_sources,
        "include_arguments": include_arguments,
        "imports": {
            name: [
                {
                    "library": library,
                    "procedure": procedure,
                    "slot": f"__imp_{procedure}",
                }
                for library, procedures in _windows_profile_imports(name, utf8=utf8,
                    long_paths=long_paths, user_link_aliases=user_link_aliases,
                    observer_workers=observer_workers, generation_scheduler=generation_scheduler)
                for procedure in procedures
            ]
            for name in tool_names
        },
        "links": links,
        "producer_tools": list(PRODUCER_NAMES),
        "sources": sources,
        "workers": int(linux_plan["workers"]),
    }


def _windows_link_arguments(
    tool_name: str,
    output: Path,
    objects: dict[str, Path],
    link_order: Sequence[str],
    *,
    utf8: bool = False,
    long_paths: bool = False,
    user_link_aliases: bool = False,
    observer_workers: bool = False,
    generation_scheduler: bool = False,
) -> list[str | Path]:
    arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    for selector in _windows_import_selectors(tool_name, utf8=utf8,
        long_paths=long_paths, user_link_aliases=user_link_aliases,
        observer_workers=observer_workers, generation_scheduler=generation_scheduler):
        arguments.extend(("--import", selector))
    arguments.extend(("-o", output))
    arguments.extend(objects[name] for name in link_order)
    return arguments


def _windows_plan_configuration(native_plan: dict[str, object]) -> WindowsPlanProfile:
    links = _require_object(native_plan.get("links"), "Windows build plan links")
    names = _plan_tool_names(links, "Windows build plan")
    imports = _require_object(native_plan.get("imports"), "Windows build plan imports")
    profiles = ((False, False, False), (True, False, False), (True, True, False),
                (True, False, True), (True, True, True))
    options = [(*profile, workers, False) for profile in profiles for workers in (False, True)]
    options.append((True, True, True, True, True))
    for utf8, long_paths, user_link_aliases, observer_workers, generation_scheduler in options:
        expected = {
            name: [{"library": library, "procedure": procedure, "slot": "__imp_" + procedure}
                   for library, procedures in _windows_profile_imports(name, utf8=utf8,
                       long_paths=long_paths, user_link_aliases=user_link_aliases,
                       observer_workers=observer_workers,
                       generation_scheduler=generation_scheduler) for procedure in procedures]
            for name in names
        }
        if imports == expected:
            assembly = _require_list(native_plan.get("assembly_sources", []), "Windows assembly sources")
            if observer_workers and "cupidbuild" not in names:
                raise BootstrapError("Windows observer-worker profile requires CupidBuild")
            for bridge_name, selected, label in (
                    ("final_path_start", user_link_aliases, "user-link"),
                    ("observer_thread", observer_workers, "observer-worker"),
                    ("generation_clock", generation_scheduler, "generation scheduler")):
                bridge = [row for row in assembly
                          if _require_object(row, "Windows assembly source").get("name") == bridge_name]
                if bridge != ([{"name": bridge_name,
                               "path": f"/toolchain/hosted/i386-windows/{bridge_name}.asm"}]
                              if selected else []):
                    raise BootstrapError(f"Windows {label} bridge differs from the import profile")
                for name in names:
                    order = _require_list(links[name], "Windows link order")
                    if order.count(bridge_name) != int(selected and name == "cupidbuild"):
                        raise BootstrapError(f"Windows {label} bridge role differs from the import profile")
            return WindowsPlanProfile(utf8, long_paths, user_link_aliases, observer_workers,
                                      generation_scheduler)
    raise BootstrapError("Windows build plan imports differ from a complete ANSI or UTF-8 cohort")


def _windows_plan_profile(native_plan: dict[str, object]) -> tuple[bool, bool, bool]:
    profile = _windows_plan_configuration(native_plan)
    return profile.utf8, profile.long_paths, profile.user_link_aliases


def _windows_plan_uses_utf8(native_plan: dict[str, object]) -> bool:
    return _windows_plan_profile(native_plan)[0]


WINDOWS_GENERATION_PLAN_SHA256 = "2b2396821d32fb8eb69d3a3765a943a7825b16ea06732c0ae7a2eff06d4b4be2"
WINDOWS_GENERATION_DEFINITIONS = (
    "_WIN32=1", "CUPID_WINDOWS_UTF8=1", "CUPID_WINDOWS_BUILD=1",
    "CUPID_WINDOWS_PUBLICATION=1", "CUPID_WINDOWS_LONG_PATHS=1",
    "CUPIDBUILD_SDK_SEED_PROFILE=1", "CUPID_TOOLCHAIN_MANIFEST_LIVE=1",
    "CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1", "CUPIDBUILD_WINDOWS_GENERATION=1",
)


def _windows_generation_jobs(native_plan: dict[str, object]) -> bytes:
    """Encode source roles, dependency names, and PE imports for CupidBuild."""
    raw_sources = native_plan["sources"]
    assembly = native_plan["assembly_sources"]
    links = native_plan["links"]
    compiler, peers = _compiler_stage_sources(raw_sources, links, [row["name"] for row in assembly])
    flags = {name: 2 << index for index, name in enumerate(WINDOWS_GENERATION_DEFINITIONS)}

    def compile_job(row):
        options = int(row["gnu_extensions"]) | sum(flags[name] for name in row["definitions"])
        return f'{row["name"]}.o', options, (row["path"],), None

    def link_job(name):
        return (f"{name}.exe", 0, tuple(f"{role}.o" for role in links[name]), native_plan["imports"][name])

    groups = (
        [compile_job(row) for row in compiler],
        [(f'{row["name"]}.o', 0, (row["path"],), None) for row in assembly],
        [link_job("cupidc")],
        [compile_job(row) for row in peers],
        [link_job(name) for name in _plan_tool_names(links, "Windows build plan") if name != "cupidc"],
    )
    payload = bytearray(struct.pack("<I", native_plan["workers"]))

    def text(value):
        word = value.encode("ascii") + b"\0"
        payload.extend(struct.pack("<I", len(word)))
        payload.extend(word)

    for jobs in groups:
        payload.extend(struct.pack("<I", len(jobs)))
        for output, options, inputs, imports in jobs:
            text(output)
            payload.extend(struct.pack("<II", options, len(inputs)))
            for name in inputs:
                text(name)
            if imports is not None:
                payload.extend(struct.pack("<I", len(imports)))
                for entry in imports:
                    text(entry["library"])
                    text(entry["procedure"])
    return bytes(payload)


def _windows_generation_request(producers: dict[str, Path], native_plan: dict[str, object]) -> tuple[Path, bytes]:
    if _build_plan_sha256(native_plan) not in (WINDOWS_GENERATION_PLAN_SHA256, CHECKOUT_WINDOWS_PLAN_SHA256):
        raise BootstrapError("native Windows SDK generation requires the checked Windows SDK plan")
    producer_root = producers["cupidc"].parent
    payload = bytearray(b"CUPWIN1\n")
    for name in ("cupidc", "cupidasm", "cupidld", "cupiddis"):
        executable = producers[name]
        if executable.parent != producer_root or executable.name != f"{name}.exe":
            raise BootstrapError("native SDK generation producers must share a stage directory")
        payload.extend(bytes.fromhex(_sha256(executable)))
    payload.extend(_windows_generation_jobs(native_plan))
    return producer_root, bytes(payload)


def _build_native_windows_generation(runner, worker, source_root, stage_directory, producers,
                                     native_plan, stage_name, profile):
    producer_root, payload = _windows_generation_request(producers, native_plan)
    if worker != producer_root / "cupidbuild.exe":
        raise BootstrapError("native SDK scheduler must come from the producer generation")
    request = stage_directory.with_suffix(".request")
    with request.open("xb") as stream:
        stream.write(payload)
    _run_clean(runner, worker, (
        "sdk-generation", source_root, producer_root, stage_directory.name,
        request.name, hashlib.sha256(payload).hexdigest(),
    ), f"{stage_name} CupidBuild for the native Windows tool generation", 12600)
    rows = (*native_plan["sources"], *native_plan["assembly_sources"])
    objects = {row["name"]: stage_directory / f'{row["name"]}.o' for row in rows}
    tools = {name: stage_directory / f"{name}.exe" for name in CANDIDATE_TOOL_NAMES}
    expected = set(objects.values()) | set(tools.values())
    if set(stage_directory.iterdir()) != expected or any(path.is_symlink() or not path.is_file() for path in expected):
        raise BootstrapError(f"{stage_name} native SDK output inventory differs")
    for path in objects.values():
        _validate_i386_relocatable(path)
    for name, path in tools.items():
        _validate_static_i386_pe32(path, int(EXPECTED_WINDOWS_TARGET["entry"]),
            _windows_profile_imports(name, utf8=profile.utf8, long_paths=profile.long_paths,
                user_link_aliases=profile.user_link_aliases, observer_workers=profile.observer_workers,
                generation_scheduler=profile.generation_scheduler))
    return Stage(objects=objects, tools=tools)


def _build_windows_stage(
    runner: ToolRunner,
    source_root: Path,
    stage_directory: Path,
    producers: dict[str, Path],
    native_plan: dict[str, object],
    stage_name: str,
) -> Stage:
    profile = _windows_plan_configuration(native_plan)
    utf8, long_paths, user_link_aliases = profile.utf8, profile.long_paths, profile.user_link_aliases
    stage_directory.mkdir()
    first_checkout_stage = (
        stage_directory.name == "stage-two"
        and _build_plan_sha256(native_plan) == CHECKOUT_WINDOWS_PLAN_SHA256
    )
    if profile.generation_scheduler and not first_checkout_stage:
        worker = producers.get("cupidbuild")
        if worker is not None and _sdk_generation_protocol_worker(runner, worker, "CUPWIN1\n") is not None:
            return _build_native_windows_generation(runner, worker, source_root, stage_directory,
                                                    producers, native_plan, stage_name, profile)
        if stage_directory.name in ("stage-three", "stage-four"):
            raise BootstrapError(f"{stage_name} predecessor lacks the Windows SDK generation scheduler")
    raw_sources = _require_list(
        native_plan.get("sources"), "Windows build plan sources"
    )
    raw_links = _require_object(native_plan.get("links"), "Windows build plan links")
    tool_names = _plan_tool_names(raw_links, "Windows build plan")
    raw_assembly = _require_list(native_plan.get("assembly_sources"),
                                 "Windows build plan assembly sources")
    assembly_names = [str(_require_object(row, "Windows assembly source")["name"])
                      for row in raw_assembly]
    compiler_sources, peer_sources = _compiler_stage_sources(raw_sources, raw_links, assembly_names)
    compiler = producers["cupidc"]
    include_arguments = [
        str(argument)
        for argument in _require_list(
            native_plan.get("include_arguments"),
            "Windows build plan include arguments",
        )
    ]

    def compile_source(raw_source: object) -> tuple[str, Path]:
        source = _require_object(raw_source, "Windows build source")
        name = str(source["name"])
        logical_source = str(source["path"])
        object_path = stage_directory / f"{name}.o"
        arguments: list[str | Path] = ["--root", source_root]
        for definition in _require_list(
            source.get("definitions"),
            f"Windows build source definitions: {name}",
        ):
            arguments.extend(("-D", str(definition)))
        arguments.extend(
            ("-c", logical_source, *include_arguments)
        )
        if source["gnu_extensions"]:
            arguments.append("--gnu")
        arguments.extend(
            ("-o", _logical_path(source_root, object_path))
        )
        _run_clean(
            runner,
            compiler,
            arguments,
            f"{stage_name} native CupidC for {logical_source}",
            360,
        )
        _validate_i386_relocatable(object_path)
        _certify_relocatable_code_anchors(
            runner,
            producers["cupiddis"],
            object_path,
            f"{stage_name} native CupidC for {logical_source}",
        )
        return name, object_path

    workers = int(native_plan["workers"])
    with ThreadPoolExecutor(max_workers=workers) as executor:
        compiled = list(executor.map(compile_source, compiler_sources))
    objects = dict(compiled)

    for raw_source in raw_assembly:
        source = _require_object(raw_source, "Windows assembly source")
        name = str(source["name"])
        source_path = source_root / str(source["path"]).lstrip("/")
        object_path = stage_directory / f"{name}.o"
        _run_clean(
            runner,
            producers["cupidasm"],
            ["-f", "elf32", source_path, "-o", object_path],
            f"{stage_name} native CupidASM for {source['path']}",
            120,
        )
        _validate_i386_relocatable(object_path)
        _certify_relocatable_code_anchors(
            runner,
            producers["cupiddis"],
            object_path,
            f"{stage_name} native {name} startup",
        )
        objects[name] = object_path

    def link_tool(tool_name: str) -> Path:
        link_order = [
            str(name)
            for name in _require_list(
                raw_links.get(tool_name),
                f"Windows build plan links: {tool_name}",
            )
        ]
        for name in link_order:
            if name not in objects:
                raise BootstrapError(
                    "Windows build plan links an unknown object: "
                    f"{tool_name}: {name}"
                )
        executable = stage_directory / f"{tool_name}.exe"
        _run_clean(
            runner,
            producers["cupidld"],
            _windows_link_arguments(
                tool_name, executable, objects, link_order, utf8=utf8, long_paths=long_paths,
                user_link_aliases=user_link_aliases, observer_workers=profile.observer_workers,
                generation_scheduler=profile.generation_scheduler,
            ),
            f"{stage_name} native CupidLD for {tool_name}",
            180,
        )
        _validate_static_i386_pe32(
            executable,
            int(EXPECTED_WINDOWS_TARGET["entry"]),
            _windows_profile_imports(tool_name, utf8=utf8, long_paths=long_paths,
                user_link_aliases=user_link_aliases, observer_workers=profile.observer_workers,
                generation_scheduler=profile.generation_scheduler),
        )
        return executable

    compiler = link_tool("cupidc")
    tools = {"cupidc": compiler}
    with ThreadPoolExecutor(max_workers=workers) as executor:
        objects.update(executor.map(compile_source, peer_sources))
    for tool_name in tool_names:
        if tool_name != "cupidc":
            tools[tool_name] = link_tool(tool_name)
    return Stage(objects=objects, tools={name: tools[name] for name in tool_names})


def _compare_windows_stages(
    stage_three: Stage,
    stage_four: Stage,
    c_source_names: Sequence[str],
    assembly_names: Sequence[str],
    expected_tool_names: Sequence[str],
) -> dict[str, object]:
    tool_names = _plan_tool_names(
        stage_three.tools, "native Windows stage-three"
    )
    if tuple(tool_names) != tuple(expected_tool_names):
        raise BootstrapError(
            "native Windows stage-three tool inventory differs"
        )
    if set(stage_four.tools) != set(tool_names):
        raise BootstrapError(
            "native Windows stage-four tool inventory differs"
        )
    for name in (*c_source_names, *assembly_names):
        if (
            stage_three.objects[name].read_bytes()
            != stage_four.objects[name].read_bytes()
        ):
            kind = "C" if name in c_source_names else "assembly"
            raise BootstrapError(
                f"native Windows {kind} object differs between stage "
                "three and stage four: "
                f"{name}"
            )
    for name in tool_names:
        if (
            stage_three.tools[name].read_bytes()
            != stage_four.tools[name].read_bytes()
        ):
            raise BootstrapError(
                "native Windows tool image differs between stage three "
                f"and stage four: {name}"
            )
    return {
        "all_equal": True,
        "assembly_objects": len(assembly_names),
        "c_objects": len(c_source_names),
        "compared_generations": ["stage-three", "stage-four"],
        "tool_images": len(tool_names),
    }


def _compare_stages(
    stage_three: Stage,
    stage_four: Stage,
    source_names: Sequence[str],
) -> dict[str, object]:
    tool_names = _plan_tool_names(stage_three.tools, "stage-three")
    if set(stage_four.tools) != set(tool_names):
        raise BootstrapError("stage-four tool inventory differs")
    for name in source_names:
        if (
            stage_three.objects[name].read_bytes()
            != stage_four.objects[name].read_bytes()
        ):
            raise BootstrapError(
                f"C object differs between stage three and stage four: {name}"
            )
    if (
        stage_three.objects["start"].read_bytes()
        != stage_four.objects["start"].read_bytes()
    ):
        raise BootstrapError(
            "startup object differs between stage three and stage four"
        )
    for name in tool_names:
        if (
            stage_three.tools[name].read_bytes()
            != stage_four.tools[name].read_bytes()
        ):
            raise BootstrapError(
                "tool image differs between stage three and stage four: "
                f"{name}"
            )
    return {
        "all_equal": True,
        "c_objects": len(source_names),
        "compared_generations": ["stage-three", "stage-four"],
        "startup_objects": 1,
        "tool_images": len(tool_names),
    }


def _run_stage_pair(
    runner: ToolRunner,
    stage_two: Stage,
    stage_three: Stage,
    tool_name: str,
    stage_two_arguments: Sequence[str | Path],
    stage_three_arguments: Sequence[str | Path] | None = None,
    timeout: int = 60,
) -> subprocess.CompletedProcess[str]:
    if stage_three_arguments is None:
        stage_three_arguments = stage_two_arguments
    try:
        stage_two_result = runner.run(
            stage_two.tools[tool_name], stage_two_arguments, timeout
        )
        stage_three_result = runner.run(
            stage_three.tools[tool_name], stage_three_arguments, timeout
        )
    except (OSError, subprocess.TimeoutExpired) as error:
        raise BootstrapError(
            f"{tool_name} behavior check could not run: {error}"
        ) from error
    if (
        stage_three_result.returncode != stage_two_result.returncode
        or stage_three_result.stdout != stage_two_result.stdout
        or stage_three_result.stderr != stage_two_result.stderr
    ):
        def observed_text(value: str) -> str:
            limit = 512
            if len(value) > limit:
                value = (
                    value[:limit]
                    + f"... ({len(value) - limit} characters omitted)"
                )
            return repr(value)

        raise BootstrapError(
            f"{tool_name} behavior differs across stages: "
            f"stage-three status {stage_two_result.returncode}, stdout "
            f"{observed_text(stage_two_result.stdout)}, stderr "
            f"{observed_text(stage_two_result.stderr)}; stage-four status "
            f"{stage_three_result.returncode}, stdout "
            f"{observed_text(stage_three_result.stdout)}, stderr "
            f"{observed_text(stage_three_result.stderr)}"
        )
    return stage_two_result


def _certify_stage_pair_relocatable_code_anchors(
    runner: ToolRunner,
    stage_two: Stage,
    stage_three: Stage,
    stage_two_object: Path,
    stage_three_object: Path,
    label: str,
) -> None:
    result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        (
            "--require-known",
            "--require-local-targets",
            "--require-code-anchors",
            stage_two_object,
        ),
        (
            "--require-known",
            "--require-local-targets",
            "--require-code-anchors",
            stage_three_object,
        ),
        120,
    )
    _expect_status(result, 0, label)
    if result.stdout or result.stderr:
        raise BootstrapError(f"{label} produced unexpected command output")


def _corrupt_candidate_entry_instruction(
    contents: bytes, image_name: str
) -> bytes:
    image = bytearray(contents)
    entry_offset: int | None = None
    if image[:4] == b"\x7fELF":
        if len(image) < 52:
            raise BootstrapError(
                f"cannot corrupt truncated candidate ELF image: {image_name}"
            )
        entry = struct.unpack_from("<I", image, 24)[0]
        program_offset = struct.unpack_from("<I", image, 28)[0]
        program_size = struct.unpack_from("<H", image, 42)[0]
        program_count = struct.unpack_from("<H", image, 44)[0]
        if program_size < 32:
            raise BootstrapError(
                f"cannot locate candidate ELF entry: {image_name}"
            )
        for index in range(program_count):
            offset = program_offset + index * program_size
            if offset + 32 > len(image):
                raise BootstrapError(
                    f"cannot locate candidate ELF entry: {image_name}"
                )
            program_type, file_offset, virtual_address = struct.unpack_from(
                "<III", image, offset
            )
            file_size, memory_size = struct.unpack_from(
                "<II", image, offset + 16
            )
            flags = struct.unpack_from("<I", image, offset + 24)[0]
            if program_type == 1 and flags & 1:
                entry_offset = _file_backed_entry_offset(
                    entry,
                    virtual_address,
                    memory_size,
                    file_offset,
                    file_size,
                    2,
                )
                if entry_offset is not None:
                    break
    elif image[:2] == b"MZ":
        if len(image) < 0x40:
            raise BootstrapError(
                f"cannot corrupt truncated candidate PE32 image: {image_name}"
            )
        pe_offset = struct.unpack_from("<I", image, 0x3C)[0]
        if pe_offset + 24 > len(image) or image[pe_offset : pe_offset + 4] != (
            b"PE\0\0"
        ):
            raise BootstrapError(
                f"cannot locate candidate PE32 entry: {image_name}"
            )
        section_count = struct.unpack_from("<H", image, pe_offset + 6)[0]
        optional_size = struct.unpack_from("<H", image, pe_offset + 20)[0]
        optional_offset = pe_offset + 24
        if optional_offset + optional_size > len(image) or optional_size < 96:
            raise BootstrapError(
                f"cannot locate candidate PE32 entry: {image_name}"
            )
        entry_rva = struct.unpack_from("<I", image, optional_offset + 16)[0]
        section_offset = optional_offset + optional_size
        for index in range(section_count):
            offset = section_offset + index * 40
            if offset + 40 > len(image):
                raise BootstrapError(
                    f"cannot locate candidate PE32 entry: {image_name}"
                )
            virtual_size, virtual_address, raw_size, file_offset = (
                struct.unpack_from("<IIII", image, offset + 8)
            )
            flags = struct.unpack_from("<I", image, offset + 36)[0]
            if flags & 0x20000000:
                entry_offset = _file_backed_entry_offset(
                    entry_rva,
                    virtual_address,
                    virtual_size,
                    file_offset,
                    raw_size,
                    2,
                )
                if entry_offset is not None:
                    break
    else:
        raise BootstrapError(
            f"cannot identify candidate image format: {image_name}"
        )
    if entry_offset is None or entry_offset + 2 > len(image):
        raise BootstrapError(
            f"cannot locate file-backed candidate entry: {image_name}"
        )
    image[entry_offset : entry_offset + 2] = b"\x0f\xff"
    return bytes(image)


def _check_assembly_conditionals_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
) -> None:
    source = behavior_root / "conditionals.asm"
    outputs = tuple(behavior_root / f"{name}-conditionals.bin"
                    for name in ("stage-three", "stage-four"))
    source.write_text(
        "%define ENABLED 0\n%ifdef ENABLED\n"
        "%ifndef MISSING\ndb 42\n%else\ndb 0\n%endif\n"
        "%else\ninvalid \"unterminated\n%endif_extra \"unterminated\n"
        "%include \"absent.asm\"\n\r%endif\n",
        encoding="ascii", newline="\n",
    )
    result = _run_stage_pair(
        runner, stage_two, stage_three, "cupidasm",
        ["-f", "bin", source, "-o", outputs[0]],
        ["-f", "bin", source, "-o", outputs[1]], 60,
    )
    _expect_status(result, 0, "CupidASM definition conditionals")
    if result.stdout or result.stderr or any(p.read_bytes() != b"*" for p in outputs):
        raise BootstrapError("CupidASM conditional selection differs")
    source.write_text("%ifndef MISSING\ndb 42\n", encoding="ascii", newline="\n")
    result = _run_stage_pair(
        runner, stage_two, stage_three, "cupidasm",
        ["-f", "bin", source, "-o", outputs[0]],
        ["-f", "bin", source, "-o", outputs[1]], 60,
    )
    _expect_status(result, 1, "CupidASM unterminated conditional")
    if (result.stdout or "unterminated conditional" not in result.stderr
            or any(p.read_bytes() != b"*" for p in outputs)):
        raise BootstrapError("CupidASM conditional failure differs")


def _check_candidate_image_certification_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    label_prefix: str,
) -> None:
    strict_flags = (
        "--require-known",
        "--require-local-targets",
        "--require-code-anchors",
    )
    for tool_name in CANDIDATE_TOOL_NAMES:
        result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupiddis",
            (*strict_flags, stage_two.tools[tool_name]),
            (*strict_flags, stage_three.tools[tool_name]),
            360,
        )
        label = f"{label_prefix}CupidDis {tool_name} image"
        _expect_status(result, 0, label)
        if result.stdout or result.stderr:
            raise BootstrapError(f"{label} produced unexpected command output")

    source_image = stage_two.tools["cupidbuild"]
    corrupted_image = behavior_root / (
        f"corrupted-cupidbuild{source_image.suffix}"
    )
    corrupted_image.write_bytes(
        _corrupt_candidate_entry_instruction(
            source_image.read_bytes(), source_image.name
        )
    )
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        (*strict_flags, corrupted_image),
        (*strict_flags, corrupted_image),
        360,
    )
    label = f"{label_prefix}CupidDis corrupted CupidBuild image"
    _expect_status(failure_result, 1, label)
    if (
        failure_result.stdout
        or "code check failed" not in failure_result.stderr
    ):
        raise BootstrapError(f"{label} failure output differs")


def _expect_status(
    result: subprocess.CompletedProcess[str],
    expected: int,
    label: str,
) -> None:
    if result.returncode != expected:
        details = result.stderr.strip() or result.stdout.strip()
        suffix = f": {details}" if details else ""
        raise BootstrapError(
            f"{label} returned {result.returncode}, expected "
            f"{expected}{suffix}"
        )


def _retarget_native_windows_behavior_seed(
    seed_inputs: SeedInputs,
    native_plan_sha256: str,
    linux_plan: dict[str, object],
    source_snapshot: dict[str, dict[str, object]],
    *,
    utf8: bool = False,
    long_paths: bool = False,
    user_link_aliases: bool = False,
    observer_workers: bool = False,
    parent_plan_seed: SeedInputs | None = None,
) -> SeedInputs:
    if seed_inputs.manifest.get("schema") != PROMOTED_WINDOWS_SEED_SCHEMA:
        return seed_inputs
    digest = _require_lower_hex(
        native_plan_sha256,
        64,
        "native Windows behavior build plan SHA-256",
    )
    if digest != _build_plan_sha256(_windows_build_plan(linux_plan, utf8=utf8,
        long_paths=long_paths, user_link_aliases=user_link_aliases,
        observer_workers=observer_workers)):
        raise BootstrapError("native Windows behavior build plan differs")
    if not source_snapshot:
        raise BootstrapError("native Windows behavior source snapshot is empty")
    document = json.loads(seed_inputs.manifest_bytes)
    provenance = _require_object(document.get("provenance"), "provenance")
    if "native_build_plan_sha256" not in provenance:
        raise BootstrapError(
            "native Windows behavior seed build plan is unavailable"
        )
    if long_paths or user_link_aliases or observer_workers:
        if parent_plan_seed is None:
            raise BootstrapError("native Windows behavior parent plan seed is unavailable")
        _require_seed_pair_identity(seed_inputs, parent_plan_seed)
        # Rebuilding the reviewed profile keeps its recorded lineage. Its own
        # manifest is an execution input, not a new parent of unchanged bytes.
        if (
            type(provenance.get("source_input_count")) is int
            and provenance["source_input_count"] == len(source_snapshot)
            and provenance.get("source_snapshot_sha256")
            == _source_snapshot_sha256(source_snapshot)
            and provenance.get("native_build_plan_sha256") == digest
            and provenance.get("linux_candidate_build_plan_sha256")
            == _build_plan_sha256(linux_plan)
        ):
            return seed_inputs
        provenance["parent_execution_seed_manifest_sha256"] = seed_inputs.manifest_sha256
        provenance["parent_execution_seed_source_revision"] = provenance["source_revision"]
        provenance["parent_plan_seed_manifest_sha256"] = parent_plan_seed.manifest_sha256
        provenance["parent_plan_seed_source_revision"] = parent_plan_seed.manifest["provenance"]["source_revision"]
    provenance["native_build_plan_sha256"] = digest
    provenance["linux_candidate_build_plan_sha256"] = _build_plan_sha256(linux_plan)
    provenance["source_input_count"] = len(source_snapshot)
    provenance["source_snapshot_sha256"] = _source_snapshot_sha256(source_snapshot)
    manifest_bytes = (
        json.dumps(document, indent=2, sort_keys=True, ensure_ascii=True)
        + "\n"
    ).encode("ascii")
    return SeedInputs(
        manifest=document,
        manifest_bytes=manifest_bytes,
        manifest_sha256=hashlib.sha256(manifest_bytes).hexdigest(),
        live_manifest_path=seed_inputs.live_manifest_path,
        artifact_bytes=seed_inputs.artifact_bytes,
        tools=seed_inputs.tools,
    )


def _materialize_behavior_seed(
    seed_inputs: SeedInputs,
    behavior_root: Path,
    directory_name: str = "cupidbuild-seed",
    stage: Stage | None = None,
) -> Path:
    manifest_bytes = seed_inputs.manifest_bytes
    artifact_bytes = seed_inputs.artifact_bytes
    artifact_files = {
        name: seed_inputs.tools[name].name for name, _contents in artifact_bytes
    }
    if stage is not None:
        if set(stage.tools) != set(CANDIDATE_TOOL_NAMES):
            raise BootstrapError(
                "behavior seed stage tool inventory differs"
            )
        document = json.loads(seed_inputs.manifest_bytes)
        artifacts = _require_list(document.get("artifacts"), "artifacts")
        records: dict[str, dict[str, object]] = {}
        for raw_artifact in artifacts:
            artifact = _require_object(raw_artifact, "artifact")
            name = str(artifact.get("name"))
            if name in records:
                raise BootstrapError(
                    "behavior seed artifact inventory has duplicates"
                )
            records[name] = artifact
        if set(records) != set(CANDIDATE_TOOL_NAMES):
            raise BootstrapError(
                "behavior seed artifact inventory differs"
            )
        staged_bytes: list[tuple[str, bytes]] = []
        for name in CANDIDATE_TOOL_NAMES:
            payload = stage.tools[name].read_bytes()
            record = records[name]
            filename = str(record.get("file"))
            if Path(filename).name != filename:
                raise BootstrapError("behavior seed artifact name is invalid")
            record["sha256"] = hashlib.sha256(payload).hexdigest()
            record["size"] = len(payload)
            artifact_files[name] = filename
            staged_bytes.append((name, payload))
        manifest_bytes = (
            json.dumps(document, indent=2, sort_keys=True, ensure_ascii=True)
            + "\n"
        ).encode("ascii")
        artifact_bytes = tuple(staged_bytes)

    if seed_inputs.behavior_release is not None:
        manifest_bytes = seed_inputs.behavior_release.manifest_bytes(
            manifest_bytes, artifact_bytes
        )

    seed_root = behavior_root / directory_name
    seed_root.mkdir()
    manifest_path = seed_root / seed_inputs.live_manifest_path.name
    manifest_path.write_bytes(manifest_bytes)
    if seed_inputs.behavior_release is not None:
        (seed_root / "seed-release.json").write_bytes(
            seed_inputs.behavior_release.payload
        )
    for tool_name, contents in artifact_bytes:
        artifact_path = seed_root / artifact_files[tool_name]
        artifact_path.write_bytes(contents)
        artifact_path.chmod(0o700)
    return manifest_path


def _materialize_behavior_seed_pair(
    seed_inputs: SeedInputs,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
) -> tuple[Path, Path]:
    return (
        _materialize_behavior_seed(
            seed_inputs, behavior_root, "stage-three-seed", stage_two
        ),
        _materialize_behavior_seed(
            seed_inputs, behavior_root, "stage-four-seed", stage_three
        ),
    )


_CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD = (
    b"\xff\xd8"
    b"\xff\xc0\x00\x0b\x08\x00\x01\x00\x01\x01\x01\x11\x00"
    b"\xff\xda\x00\x08\x01\x01\x00\x00\x3f\x00"
    b"\xff\xd9"
)


def _check_cupidbuild_cupidobj_runner_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    runner_root = behavior_root / "cupidobj-runner"
    runner_root.mkdir()
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, runner_root, stage_two, stage_three
        )
    )
    input_path = runner_root / "runner-input.txt"
    input_path.write_bytes(b"first\r\nsecond\r\n")
    stage_two_output = runner_root / "stage-three-cupidobj-runner.o"
    stage_three_output = runner_root / "stage-four-cupidobj-runner.o"
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "run",
            "--seed-manifest",
            manifest,
            "--root",
            runner_root,
            "--tool",
            "cupidobj",
            "--",
        ]
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "wrap-text",
            input_path.name,
            "--identity",
            "fixed-point-runner.txt",
            "-o",
            stage_two_output.name,
        ],
        [
            *common_arguments(stage_three_manifest),
            "wrap-text",
            input_path.name,
            "--identity",
            "fixed-point-runner.txt",
            "-o",
            stage_three_output.name,
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild checked CupidObj runner",
    )
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild checked CupidObj output differs"
        )
    _validate_i386_relocatable(stage_two_output)

    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--definitely-invalid-option",
        ],
        [
            *common_arguments(stage_three_manifest),
            "--definitely-invalid-option",
        ],
        180,
    )
    _expect_status(
        failure_result,
        2,
        f"{label_prefix}CupidBuild checked CupidObj invalid option",
    )
    if (
        failure_result.stdout
        or "usage: cupidobj" not in failure_result.stderr
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild checked CupidObj failure differs"
        )


def _check_cupidbuild_cupidc_runner_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    runner_root = behavior_root / "cupidc-runner"
    runner_root.mkdir()
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, runner_root, stage_two, stage_three
        )
    )
    valid_source = runner_root / "runner-valid.cc"
    invalid_source = runner_root / "runner-invalid.cc"
    valid_source.write_text(
        "int checked_runner_value(void) { return 42; }\n",
        encoding="utf-8",
    )
    invalid_source.write_text(
        "int checked_runner_broken( {\n",
        encoding="utf-8",
    )
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "run",
            "--seed-manifest",
            manifest,
            "--root",
            runner_root,
            "--tool",
            "cupidc",
            "--",
        ]

    help_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [*common_arguments(stage_two_manifest), "--help"],
        [*common_arguments(stage_three_manifest), "--help"],
        180,
    )
    _expect_status(
        help_result,
        0,
        f"{label_prefix}CupidBuild checked CupidC help",
    )
    if "usage: cupidc" not in help_result.stdout or help_result.stderr:
        raise BootstrapError(
            f"{label_prefix}CupidBuild checked CupidC help differs"
        )

    def compile_arguments(manifest: Path) -> list[str | Path]:
        return [
            *common_arguments(manifest),
            "--root",
            runner_root,
            "--freestanding",
            "-c",
            "/runner-valid.cc",
        ]
    stage_two_output = runner_root / "stage-three-cupidc-runner.o"
    stage_three_output = runner_root / "stage-four-cupidc-runner.o"
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *compile_arguments(stage_two_manifest),
            "-o",
            "/stage-three-cupidc-runner.o",
        ],
        [
            *compile_arguments(stage_three_manifest),
            "-o",
            "/stage-four-cupidc-runner.o",
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild checked CupidC compile",
    )
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild checked CupidC output differs"
        )
    _validate_i386_relocatable(stage_two_output)

    sentinel = b"preserved CupidBuild checked CupidC output\n"
    stage_two_failure = runner_root / "stage-three-cupidc-failure.o"
    stage_three_failure = runner_root / "stage-four-cupidc-failure.o"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    def failure_arguments(manifest: Path) -> list[str | Path]:
        return [
            *common_arguments(manifest),
            "--root",
            runner_root,
            "--freestanding",
            "-c",
            "/runner-invalid.cc",
        ]
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *failure_arguments(stage_two_manifest),
            "-o",
            "/stage-three-cupidc-failure.o",
        ],
        [
            *failure_arguments(stage_three_manifest),
            "-o",
            "/stage-four-cupidc-failure.o",
        ],
        180,
    )
    _expect_status(
        failure_result,
        1,
        f"{label_prefix}CupidBuild checked CupidC invalid source",
    )
    if (
        failure_result.stdout
        or "/runner-invalid.cc:1:" not in failure_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild checked CupidC failure differs"
        )


def _check_cupidbuild_compile_kernel_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    compile_root = behavior_root / "cupidbuild-compile-kernel"
    compile_root.mkdir()
    roots = (
        compile_root / "stage-three-root",
        compile_root / "stage-four-root",
    )
    for root in roots:
        root.mkdir()
    manifests = (
        _materialize_behavior_seed(seed_inputs, roots[0], "seed", stage_two),
        _materialize_behavior_seed(seed_inputs, roots[1], "seed", stage_three),
    )
    code_source = "kernel/core/string.cc"
    data_source = "kernel/cpu/ksyms_data.cc"
    code = (
        '#include "string.h"\n'
        'const char *closed_source_file = __FILE__;\n'
        'unsigned int closed_kernel_value(unsigned int value) {\n'
        '    return value + CLOSED_KERNEL_VALUE;\n'
        '}\n'
    )
    fixtures = {
        code_source: code,
        "kernel/core/string.h": '#include "types.h"\n',
        "kernel/core/types.h": "#define CLOSED_KERNEL_VALUE 42u\n",
        data_source: (
            '#include "ksyms.h"\n'
            'const unsigned int closed_kernel_data[] = {\n'
            '    CLOSED_KERNEL_VALUE, sizeof(unsigned int)\n'
            '};\n'
        ),
        "kernel/cpu/ksyms.h": '#include "../core/types.h"\n',
    }
    for root in roots:
        for logical, contents in fixtures.items():
            path = root / logical
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(contents, encoding="ascii", newline="\n")

    def output_paths(source: str) -> tuple[Path, Path]:
        return tuple(root / Path(source).with_suffix(".o") for root in roots)

    def arguments(index: int, source: str) -> list[str | Path]:
        return [
            "compile-kernel", "--seed-manifest", manifests[index],
            "--root", roots[index], "--source", source,
            "--output", Path(source).with_suffix(".o").as_posix(),
        ]

    def check_cleanup() -> None:
        for root in roots:
            if any(
                path.name.startswith(".cupidbuild-")
                or path.name.endswith(".cupidbuild.lock")
                for path in root.rglob("*")
            ):
                raise BootstrapError(
                    f"{label_prefix}CupidBuild kernel compile left transaction files"
                )

    def compile_pair(source: str) -> subprocess.CompletedProcess[str]:
        result = _run_stage_pair(
            runner, stage_two, stage_three, "cupidbuild",
            arguments(0, source), arguments(1, source),
            610 if source == data_source else 190,
        )
        check_cleanup()
        return result

    def success(source: str, expected: bytes | None = None) -> bytes:
        result = compile_pair(source)
        _expect_status(result, 0, f"{label_prefix}CupidBuild kernel compile")
        outputs = output_paths(source)
        contents = outputs[0].read_bytes()
        if (
            result.stdout or result.stderr
            or contents != outputs[1].read_bytes()
            or (expected is not None and contents != expected)
        ):
            raise BootstrapError(
                f"{label_prefix}CupidBuild kernel compile output differs"
            )
        _validate_i386_relocatable(outputs[0])
        # Inspect the section table so the data fixture must remain data-only.
        section_offset = struct.unpack_from("<I", contents, 32)[0]
        section_size, section_count = struct.unpack_from("<HH", contents, 46)
        if section_size != 40 or section_offset + section_count * 40 > len(contents):
            raise BootstrapError(
                f"{label_prefix}CupidBuild kernel compile section table differs"
            )
        has_code = any(
            struct.unpack_from("<I", contents, section_offset + index * 40 + 8)[0] & 4
            and struct.unpack_from("<I", contents, section_offset + index * 40 + 20)[0]
            for index in range(section_count)
        )
        if has_code != (source == code_source):
            raise BootstrapError(
                f"{label_prefix}CupidBuild kernel compile code/data policy differs"
            )
        return contents

    expected_code = success(code_source)
    success(data_source)
    code_outputs = output_paths(code_source)
    for output in code_outputs:
        os.utime(output, ns=(1_600_000_000_000_000_000,) * 2)
    replay_times = tuple(output.stat().st_mtime_ns for output in code_outputs)
    success(code_source, expected_code)
    if tuple(output.stat().st_mtime_ns for output in code_outputs) != replay_times:
        raise BootstrapError(
            f"{label_prefix}CupidBuild kernel compile rewrote an unchanged object"
        )
    sentinel = b"preserved CupidBuild kernel object\n"

    def failure(diagnostic: str) -> None:
        outputs = output_paths(code_source)
        for output in outputs:
            output.write_bytes(sentinel)
        before = tuple(output.stat().st_mtime_ns for output in outputs)
        result = compile_pair(code_source)
        _expect_status(result, 1, f"{label_prefix}CupidBuild kernel compile failure")
        if (
            result.stdout or diagnostic not in result.stderr
            or any(output.read_bytes() != sentinel for output in outputs)
            or tuple(output.stat().st_mtime_ns for output in outputs) != before
        ):
            raise BootstrapError(
                f"{label_prefix}CupidBuild kernel compile failure preservation differs"
            )

    for root in roots:
        (root / code_source).write_text("int broken( {\n", encoding="ascii")
    failure("checked CupidC failed")

    for root in roots:
        (root / code_source).write_text(code, encoding="ascii", newline="\n")
        (root / "kernel/core/types.h").unlink()
    failure("closure cannot be captured")

    for root in roots:
        (root / "kernel/core/types.h").write_text(
            fixtures["kernel/core/types.h"], encoding="ascii", newline="\n"
        )
        (root / "kernel/core/live-only.h").write_text(
            "#define LIVE_ONLY_VALUE 7\n", encoding="ascii", newline="\n"
        )
        (root / code_source).write_text(
            '#include "live-only.h"\nint live_value = LIVE_ONLY_VALUE;\n',
            encoding="ascii", newline="\n",
        )
    failure("checked CupidC failed")

    for root in roots:
        (root / code_source).write_text(code, encoding="ascii", newline="\n")
    success(code_source, expected=expected_code)


def _check_cupidbuild_compile_doom_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    compile_root = behavior_root / "cupidbuild-compile-doom"
    compile_root.mkdir()
    roots = tuple(compile_root / name for name in ("stage-three-root", "stage-four-root"))
    stages = (stage_two, stage_three)
    manifests = []
    for root, stage in zip(roots, stages):
        root.mkdir()
        _materialize_cupidbuild_profile_behavior_root(source_root, root)
        manifests.append(_materialize_behavior_seed(seed_inputs, root, "seed", stage))
    compat_source = "kernel/doom/dglibc.cc"
    tree_source = "kernel/doom/src/info.cc"
    forced_header = "kernel/doom/dglibc_compat.h"
    shared = (
        '#ifdef DEBUG\n#error DEBUG must be absent\n#endif\n'
        '#include "stage-doom.inc"\n'
        'const char *closed_doom_file = __FILE__;\n'
    )
    fixtures = {
        compat_source: shared + (
            '#ifdef DOOM_PORT_CUPIDOS\n#error tree flag in compatibility profile\n#endif\n'
            '#ifdef CLOSED_DOOM_FORCED\n#error forced include in compatibility profile\n#endif\n'
            'unsigned int closed_doom_compat(void) { return CLOSED_DOOM_VALUE; }\n'
        ),
        tree_source: shared + (
            '#if DOOM_PORT_CUPIDOS != 1\n#error missing Doom port flag\n#endif\n'
            '#ifndef CLOSED_DOOM_FORCED\n#error missing forced include\n#endif\n'
            'const char *closed_doom_save_directory = DEFAULT_SAVEGAMEDIR;\n'
            'unsigned int closed_doom_tree(void) {\n'
            '    return CLOSED_DOOM_VALUE + CLOSED_DOOM_FORCED;\n' ' }\n'
        ),
        forced_header: '#define CLOSED_DOOM_FORCED 7u\n',
        "kernel/doom/src/include_stubs/stage-doom.inc": '#define CLOSED_DOOM_VALUE 42u\n',
    }
    for root in roots:
        for logical, contents in fixtures.items():
            path = root / logical
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(contents, encoding="ascii", newline="\n")

    def output_paths(source: str) -> tuple[Path, ...]:
        return tuple(root / Path(source).with_suffix(".o") for root in roots)

    def arguments(index: int, source: str) -> list[str | Path]:
        return [
            "compile-doom", "--seed-manifest", manifests[index],
            "--root", roots[index], "--source", source,
            "--output", Path(source).with_suffix(".o").as_posix(),
        ]

    def compile_pair(source: str) -> subprocess.CompletedProcess[str]:
        result = _run_stage_pair(
            runner, stage_two, stage_three, "cupidbuild",
            arguments(0, source), arguments(1, source), 190,
        )
        for root in roots:
            if any(path.name.startswith(".cupidbuild-")
                   or path.name.endswith(".cupidbuild.lock") for path in root.rglob("*")):
                raise BootstrapError(f"{label_prefix}CupidBuild Doom compile left transaction files")
        return result

    def success(source: str, expected: bytes | None = None) -> bytes:
        result = compile_pair(source)
        _expect_status(result, 0, f"{label_prefix}CupidBuild Doom compile")
        outputs = output_paths(source)
        contents = outputs[0].read_bytes()
        if (result.stdout or result.stderr or contents != outputs[1].read_bytes()
                or (expected is not None and contents != expected)):
            raise BootstrapError(f"{label_prefix}CupidBuild Doom compile output differs")
        for output in outputs:
            _validate_i386_relocatable(output)
        return contents

    expected_compat = success(compat_source)
    expected_tree = success(tree_source)
    compat_outputs = output_paths(compat_source)
    for output in compat_outputs:
        os.utime(output, ns=(1_600_000_000_000_000_000,) * 2)
    replay_times = tuple(output.stat().st_mtime_ns for output in compat_outputs)
    success(compat_source, expected_compat)
    if tuple(output.stat().st_mtime_ns for output in compat_outputs) != replay_times:
        raise BootstrapError(f"{label_prefix}CupidBuild Doom compile rewrote an unchanged object")

    def failure(source: str, diagnostic: str) -> None:
        outputs = output_paths(source)
        sentinel = b"preserved CupidBuild Doom object\n"
        for output in outputs:
            output.write_bytes(sentinel)
        timestamps = tuple(output.stat().st_mtime_ns for output in outputs)
        result = compile_pair(source)
        _expect_status(result, 1, f"{label_prefix}CupidBuild Doom compile failure")
        if (result.stdout or not result.stderr or diagnostic not in result.stderr
                or any(output.read_bytes() != sentinel for output in outputs)
                or tuple(output.stat().st_mtime_ns for output in outputs) != timestamps):
            raise BootstrapError(f"{label_prefix}CupidBuild Doom compile failure preservation differs")

    for root in roots:
        (root / compat_source).write_text("int broken( {\n", encoding="ascii")
    failure(compat_source, "checked CupidC failed")
    for root in roots:
        (root / compat_source).write_text('#include "absent-stage-doom.h"\n', encoding="ascii")
    failure(compat_source, "checked CupidC failed")
    for root in roots:
        (root / compat_source).write_text(fixtures[compat_source], encoding="ascii")
        (root / forced_header).unlink()
    failure(tree_source, "checked CupidC failed")
    for root in roots:
        (root / forced_header).write_text(fixtures[forced_header], encoding="ascii")
        (root / tree_source).rename(root / (tree_source + ".saved"))
    failure(compat_source, "")
    for root in roots:
        (root / (tree_source + ".saved")).rename(root / tree_source)
        (root / "kernel/doom/legacy.c").write_text("int legacy;\n", encoding="ascii")
    failure(compat_source, "")
    for root in roots:
        (root / "kernel/doom/legacy.c").unlink()
    success(compat_source, expected_compat)
    success(tree_source, expected_tree)


def _check_cupidbuild_compile_production_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    compile_root = behavior_root / "cupidbuild-compile-production"
    compile_root.mkdir()
    roots = tuple(compile_root / name for name in ("stage-three-root", "stage-four-root"))
    manifests = []
    for root, stage_entry in zip(roots, (stage_two, stage_three)):
        root.mkdir()
        manifests.append(_materialize_behavior_seed(seed_inputs, root, "seed", stage_entry))
    sources = tuple("kernel/util/" + name + "_programs_gen.cc" for name in ("bin", "demos", "docs"))
    headers = ("drivers/serial.h", "kernel/core/types.h", "kernel/fs/homefs.h",
               "kernel/fs/ramfs.h", "kernel/fs/vfs.h")
    fixture = (
        '#include "../core/types.h"\n'
        '#if DEBUG != 1\n#error generated compilation requires kernel profile\n#endif\n'
        '#ifdef DOOM_PORT_CUPIDOS\n#error unexpected Doom profile\n#endif\n'
        'const char *production_file = __FILE__;\n'
        'unsigned int production_value = PRODUCTION_VALUE;\n'
    )
    for root in roots:
        for logical in (*sources, *headers):
            target = root / logical
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(fixture if logical in sources else
                              '#define PRODUCTION_VALUE 42u\n', encoding="ascii")

    def compile_pair(source: str, output_source: str | None = None) -> subprocess.CompletedProcess[str]:
        output = Path(output_source or source).with_suffix(".o").as_posix()
        arguments = [["compile-production", "--seed-manifest", manifests[index],
                      "--root", root, "--source", source, "--output", output]
                     for index, root in enumerate(roots)]
        result = _run_stage_pair(runner, stage_two, stage_three, "cupidbuild",
                                 arguments[0], arguments[1], 190)
        if any(path.name.startswith(".cupidbuild-") or path.name.endswith(".cupidbuild.lock")
               for root in roots for path in root.rglob("*")):
            raise BootstrapError(f"{label_prefix}CupidBuild production compile left transaction files")
        return result

    def outputs(source: str) -> tuple[Path, ...]:
        return tuple(root / Path(source).with_suffix(".o") for root in roots)

    def success(source: str, expected: bytes | None = None) -> bytes:
        result = compile_pair(source)
        _expect_status(result, 0, f"{label_prefix}CupidBuild production compile")
        paths = outputs(source)
        payload = paths[0].read_bytes()
        if (result.stdout or result.stderr or payload != paths[1].read_bytes()
                or (expected is not None and payload != expected)):
            raise BootstrapError(f"{label_prefix}CupidBuild production compile output differs")
        for path in paths:
            _validate_i386_relocatable(path)
        return payload

    expected = {source: success(source) for source in sources}
    replay_outputs = outputs(sources[0])
    for path in replay_outputs:
        os.utime(path, ns=(1_600_000_000_000_000_000,) * 2)
    replay_times = tuple(path.stat().st_mtime_ns for path in replay_outputs)
    success(sources[0], expected[sources[0]])
    if tuple(path.stat().st_mtime_ns for path in replay_outputs) != replay_times:
        raise BootstrapError(f"{label_prefix}CupidBuild production compile rewrote an unchanged object")

    def failure(source: str, diagnostic: str, output_source: str | None = None) -> None:
        paths = outputs(output_source or source)
        sentinel = b"preserved generated installation object\n"
        for path in paths:
            path.write_bytes(sentinel)
        old_times = tuple(path.stat().st_mtime_ns for path in paths)
        result = compile_pair(source, output_source)
        _expect_status(result, 1, f"{label_prefix}CupidBuild production compile failure")
        if (result.stdout or not result.stderr or diagnostic not in result.stderr
                or any(path.read_bytes() != sentinel for path in paths)
                or tuple(path.stat().st_mtime_ns for path in paths) != old_times):
            raise BootstrapError(f"{label_prefix}CupidBuild production compile failure preservation differs")

    for root in roots:
        (root / sources[0]).write_text("int broken( {\n", encoding="ascii")
    failure(sources[0], "checked CupidC failed")
    for root in roots:
        (root / sources[0]).write_text('#include "production-live-only.h"\n', encoding="ascii")
        (root / "kernel/util/production-live-only.h").write_text("int forbidden;\n", encoding="ascii")
    failure(sources[0], "checked CupidC failed")
    for root in roots:
        (root / sources[0]).write_text(fixture, encoding="ascii")
        (root / headers[0]).unlink()
    failure(sources[0], "closure cannot be captured")
    for root in roots:
        (root / headers[0]).write_text('#define PRODUCTION_VALUE 42u\n', encoding="ascii")
        (root / "kernel/util/unapproved_gen.cc").write_text(fixture, encoding="ascii")
    failure("kernel/util/unapproved_gen.cc", "")
    failure(sources[0], "", sources[1])
    for source in sources:
        success(source, expected[source])


def _check_cupidbuild_compile_user_behavior(
    runner: ToolRunner,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    compile_root = behavior_root / "cupidbuild-compile-user"
    compile_root.mkdir()
    roots = tuple(compile_root / name for name in ("stage-three-root", "stage-four-root"))
    manifests = []
    for root, user_stage in zip(roots, (stage_two, stage_three)):
        root.mkdir()
        manifests.append(_materialize_behavior_seed(seed_inputs, root, "seed", user_stage))
    sources = tuple("user/examples/" + name + ".cc" for name in ("cat", "hello", "ls"))
    fixture = (
        '#include "cupid.h"\n'
        '#if defined(DEBUG) || defined(__GNUC__) || defined(DOOM_PORT_CUPIDOS)\n'
        '#error user compilation requires the freestanding profile\n#endif\n'
        'const char *user_file = __FILE__;\n'
        'unsigned int user_value = USER_VALUE;\n'
    )
    header = '#define USER_VALUE 42u\n'
    for root in roots:
        (root / "user/examples").mkdir(parents=True)
        (root / "user/cupid.h").write_text(header, encoding="ascii")
        for source in sources:
            (root / source).write_text(fixture, encoding="ascii")

    def outputs(source: str) -> tuple[Path, ...]:
        return tuple(root / "user/.staged objects/nested" / Path(source).with_suffix(".o").name
                     for root in roots)

    def compile_pair(source: str, output_source: str | None = None,
                     output_name: str | None = None,
                     extra: tuple[str, ...] = ()) -> subprocess.CompletedProcess[str]:
        output = output_name or ("./user/.staged objects/unused/../nested/" +
                                 Path(output_source or source).with_suffix(".o").name)
        arguments = [["compile-user", "--seed-manifest", manifests[index],
                      "--root", root, "--source", "./" + source, "--output", output, *extra]
                     for index, root in enumerate(roots)]
        result = _run_stage_pair(runner, stage_two, stage_three, "cupidbuild",
                                 arguments[0], arguments[1], 190)
        if any(path.name.startswith(".cupidbuild-") or path.name.endswith(".cupidbuild.lock")
               for root in roots for path in root.rglob("*")):
            raise BootstrapError(f"{label_prefix}CupidBuild user compile left transaction files")
        if any((root / "user/.staged objects/unused").exists() for root in roots):
            raise BootstrapError(f"{label_prefix}CupidBuild user compile created a lexical alias directory")
        return result

    def success(source: str, expected: bytes | None = None) -> bytes:
        result = compile_pair(source)
        _expect_status(result, 0, f"{label_prefix}CupidBuild user compile")
        paths = outputs(source)
        payload = paths[0].read_bytes()
        if (result.stdout or result.stderr or payload != paths[1].read_bytes()
                or (expected is not None and payload != expected)):
            raise BootstrapError(f"{label_prefix}CupidBuild user compile output differs")
        for path in paths:
            _validate_i386_relocatable(path)
        if b"/user/examples/" + Path(source).name.encode("ascii") + b"\0" not in payload:
            raise BootstrapError(f"{label_prefix}CupidBuild user compile logical filename differs")
        return payload

    expected = {source: success(source) for source in sources}
    replay_outputs = outputs(sources[0])
    for path in replay_outputs:
        os.utime(path, ns=(1_600_000_000_000_000_000,) * 2)
    replay_times = tuple(path.stat().st_mtime_ns for path in replay_outputs)
    success(sources[0], expected[sources[0]])
    if tuple(path.stat().st_mtime_ns for path in replay_outputs) != replay_times:
        raise BootstrapError(f"{label_prefix}CupidBuild user compile rewrote an unchanged object")

    def failure(source: str, diagnostic: str, output_source: str | None = None,
                output_name: str | None = None, extra: tuple[str, ...] = (),
                status: int = 1) -> None:
        user_paths = outputs(output_source or source)
        sentinel = b"preserved user object\n"
        for path in user_paths:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(sentinel)
        user_old_times = tuple(path.stat().st_mtime_ns for path in user_paths)
        result = compile_pair(source, output_source, output_name, extra)
        _expect_status(result, status, f"{label_prefix}CupidBuild user compile failure")
        if (result.stdout or not result.stderr or diagnostic not in result.stderr
                or any(path.read_bytes() != sentinel for path in user_paths)
                or tuple(path.stat().st_mtime_ns for path in user_paths) != user_old_times):
            raise BootstrapError(f"{label_prefix}CupidBuild user compile failure preservation differs")

    for root in roots:
        (root / sources[0]).write_text("int broken( {\n", encoding="ascii")
    failure(sources[0], "checked CupidC failed")
    for root in roots:
        (root / sources[0]).write_text('#include "user-live-only.h"\n', encoding="ascii")
        (root / "user/examples/user-live-only.h").write_text("int forbidden;\n", encoding="ascii")
    failure(sources[0], "checked CupidC failed")
    for root in roots:
        (root / sources[0]).write_text(fixture, encoding="ascii")
        (root / "user/cupid.h").unlink()
    failure(sources[0], "closure cannot be captured")
    for root in roots:
        (root / "user/cupid.h").write_text(header, encoding="ascii")
        (root / "user/examples/unapproved.cc").write_text(fixture, encoding="ascii")
    failure("user/examples/unapproved.cc", "")
    failure(sources[0], "", sources[1])
    failure(sources[0], "", output_name="user/examples/cat.o")
    failure(sources[0], "", output_name="user/staged-rejected/../../cat.o")
    failure(sources[0], "usage:", extra=("--gnu",), status=2)
    if any((root / "user/staged-rejected").exists() or
           (root / "user/examples/cat.o").exists() or
           (root / "cat.o").exists() for root in roots):
        raise BootstrapError(f"{label_prefix}CupidBuild user compile prepared a rejected output")
    for user_source in sources:
        success(user_source, expected[user_source])


def _check_cupidbuild_user_abi_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    label_prefix: str,
) -> None:
    from tools.bootstrap_user_abi import check_behavior
    from tools.bootstrap_toolchain import BootstrapError as GateError

    try:
        check_behavior(runner, source_root, behavior_root, stage_two, stage_three, label_prefix)
    except GateError as error:
        # The command-line module can run as __main__; keep its public error type.
        if isinstance(error, BootstrapError):
            raise
        raise BootstrapError(str(error)) from error


def _check_cupidbuild_embed_jpeg_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    jpeg_root = behavior_root / "cupidbuild-jpeg"
    jpeg_root.mkdir()
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, jpeg_root, stage_two, stage_three
        )
    )
    asset = jpeg_root / "asset.jpg"
    asset.write_bytes(_CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD)
    stage_two_output = jpeg_root / "stage-three-cupidbuild-jpeg.o"
    stage_three_output = jpeg_root / "stage-four-cupidbuild-jpeg.o"
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "embed-jpeg",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            asset.relative_to(source_root).as_posix(),
        ]
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--output",
            stage_two_output.relative_to(source_root).as_posix(),
        ],
        [
            *common_arguments(stage_three_manifest),
            "--output",
            stage_three_output.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild JPEG embed",
    )
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild JPEG output differs"
        )
    _validate_i386_relocatable(stage_two_output)

    progressive_asset = jpeg_root / "progressive.jpg"
    progressive_asset.write_bytes(
        _CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD[:3]
        + b"\xc2"
        + _CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD[4:]
    )
    sentinel = b"preserved CupidBuild JPEG output\n"
    stage_two_failure = jpeg_root / "stage-three-jpeg-failure.o"
    stage_three_failure = jpeg_root / "stage-four-jpeg-failure.o"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    def failure_arguments(manifest: Path) -> list[str | Path]:
        return [
            "embed-jpeg",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            progressive_asset.relative_to(source_root).as_posix(),
        ]
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *failure_arguments(stage_two_manifest),
            "--output",
            stage_two_failure.relative_to(source_root).as_posix(),
        ],
        [
            *failure_arguments(stage_three_manifest),
            "--output",
            stage_three_failure.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        failure_result,
        1,
        f"{label_prefix}CupidBuild progressive JPEG",
    )
    if (
        failure_result.stdout
        or "checked CupidObj failed" not in failure_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild JPEG failure behavior differs"
        )


def _check_cupidbuild_generate_ksyms_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    elf_payload: bytes,
    label_prefix: str,
) -> None:
    ksyms_root = behavior_root / "cupidbuild-ksyms"
    ksyms_root.mkdir()
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, ksyms_root, stage_two, stage_three
        )
    )
    pass_one = ksyms_root / "kernel.elf.pass1"
    pass_one.write_bytes(elf_payload)
    stage_two_output = ksyms_root / "stage-three-ksyms_data.cc"
    stage_three_output = ksyms_root / "stage-four-ksyms_data.cc"
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "generate-ksyms",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            pass_one.relative_to(source_root).as_posix(),
        ]
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--output",
            stage_two_output.relative_to(source_root).as_posix(),
        ],
        [
            *common_arguments(stage_three_manifest),
            "--output",
            stage_three_output.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild kernel symbol source",
    )
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
        or b'__attribute__((section(".ksyms"), used, aligned(4)))'
        not in stage_two_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild kernel symbol source differs"
        )

    malformed = ksyms_root / "malformed.elf"
    malformed.write_bytes(b"not an ELF image\n")
    sentinel = b"preserved CupidBuild kernel symbol source\n"
    stage_two_failure = ksyms_root / "stage-three-ksyms-failure.cc"
    stage_three_failure = ksyms_root / "stage-four-ksyms-failure.cc"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    def failure_arguments(manifest: Path) -> list[str | Path]:
        return [
            "generate-ksyms",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            malformed.relative_to(source_root).as_posix(),
        ]
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *failure_arguments(stage_two_manifest),
            "--output",
            stage_two_failure.relative_to(source_root).as_posix(),
        ],
        [
            *failure_arguments(stage_three_manifest),
            "--output",
            stage_three_failure.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        failure_result,
        1,
        f"{label_prefix}CupidBuild malformed kernel symbol input",
    )
    if (
        failure_result.stdout
        or "checked CupidDis failed" not in failure_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild kernel symbol failure behavior differs"
        )


def _check_cupidbuild_flatten_kernel_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    flatten_root = behavior_root / "cupidbuild-flatten"
    flatten_root.mkdir(parents=True)
    kernel_root = source_root / "kernel"
    kernel_root.mkdir(parents=True)
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, flatten_root, stage_two, stage_three
        )
    )
    elf_payload = _code_anchor_executable_payload()
    pass_one = kernel_root / "kernel.elf.pass1"
    linked = kernel_root / "kernel.elf"
    pass_one.write_bytes(elf_payload)
    linked.write_bytes(elf_payload)
    code_members = []
    for index in range(498):
        member = flatten_root / f"cohort-{index:03d}.elf"
        member.write_bytes(elf_payload)
        code_members.append(member)
    code_inputs = flatten_root / "code-inputs.txt"
    code_inputs.write_text(
        "\n".join(
            (
                pass_one.relative_to(source_root).as_posix(),
                linked.relative_to(source_root).as_posix(),
                *(member.relative_to(source_root).as_posix() for member in code_members),
                "",
            )
        ),
        encoding="ascii",
        newline="\n",
    )
    stage_two_output = kernel_root / "stage-three-kernel.bin"
    stage_three_output = kernel_root / "stage-four-kernel.bin"
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "flatten-kernel",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--input-manifest",
            code_inputs.relative_to(source_root).as_posix(),
        ]
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--output",
            stage_two_output.relative_to(source_root).as_posix(),
        ],
        [
            *common_arguments(stage_three_manifest),
            "--output",
            stage_three_output.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild kernel flatten",
    )
    expected = bytes.fromhex("b8 78 56 34 12 c3")
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != expected
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild flat kernel output differs"
        )

    previous_times = (
        stage_two_output.stat().st_mtime_ns,
        stage_three_output.stat().st_mtime_ns,
    )
    code_members[-1].write_bytes(b"invalid final ELF input\n")
    final_input_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--output",
            stage_two_output.relative_to(source_root).as_posix(),
        ],
        [
            *common_arguments(stage_three_manifest),
            "--output",
            stage_three_output.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        final_input_result,
        1,
        f"{label_prefix}CupidBuild invalid final code input",
    )
    if (
        final_input_result.stdout
        or "checked CupidDis failed" not in final_input_result.stderr
        or "could not be started" in final_input_result.stderr
        or stage_two_output.read_bytes() != expected
        or stage_three_output.read_bytes() != expected
        or (
            stage_two_output.stat().st_mtime_ns,
            stage_three_output.stat().st_mtime_ns,
        ) != previous_times
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild final code input rejection differs"
        )
    code_members[-1].write_bytes(elf_payload)

    malformed = flatten_root / "malformed-code-inputs.txt"
    malformed.write_text(
        linked.relative_to(source_root).as_posix(),
        encoding="ascii",
        newline="\n",
    )
    sentinel = b"preserved CupidBuild flat kernel\n"
    stage_two_failure = kernel_root / "stage-three-flatten-failure.bin"
    stage_three_failure = kernel_root / "stage-four-flatten-failure.bin"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    def failure_arguments(manifest: Path) -> list[str | Path]:
        return [
            "flatten-kernel",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--input-manifest",
            malformed.relative_to(source_root).as_posix(),
        ]
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *failure_arguments(stage_two_manifest),
            "--output",
            stage_two_failure.relative_to(source_root).as_posix(),
        ],
        [
            *failure_arguments(stage_three_manifest),
            "--output",
            stage_three_failure.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(
        failure_result,
        1,
        f"{label_prefix}CupidBuild malformed kernel input manifest",
    )
    if (
        failure_result.stdout
        or "must end with a newline" not in failure_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild kernel flatten failure behavior differs"
        )


def _materialize_cupidbuild_profile_behavior_root(
    source_root: Path,
    profile_root: Path,
) -> None:
    header_paths: set[Path] = set()
    for relative_root in ("drivers", "kernel", "toolchain"):
        include_root = source_root / relative_root
        if include_root.is_symlink() or not include_root.is_dir():
            raise BootstrapError(
                "CupidBuild profile behavior include root is unavailable: "
                f"{relative_root}"
            )
        for path in include_root.rglob("*"):
            relative_parts = path.relative_to(include_root).parts
            if any(part.startswith(".") for part in relative_parts):
                continue
            if path.is_symlink():
                raise BootstrapError(
                    "CupidBuild profile behavior input may not be a link: "
                    f"{path.relative_to(source_root).as_posix()}"
                )
            if path.is_file() and path.suffix in {".h", ".inc"}:
                header_paths.add(path)

    doom_root = source_root / "kernel" / "doom"
    source_paths: set[Path] = set()
    for path in doom_root.rglob("*"):
        relative_parts = path.relative_to(doom_root).parts
        if any(part.startswith(".") for part in relative_parts[:-1]):
            continue
        if path.is_symlink():
            raise BootstrapError(
                "CupidBuild profile behavior source may not be a link: "
                f"{path.relative_to(source_root).as_posix()}"
            )
        if path.suffix in {".c", ".cc"}:
            if not path.is_file():
                raise BootstrapError(
                    "CupidBuild profile behavior source is not a file: "
                    f"{path.relative_to(source_root).as_posix()}"
                )
            source_paths.add(path)

    for source in sorted(header_paths | source_paths):
        relative = source.relative_to(source_root)
        destination = profile_root / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)


def _check_cupidbuild_generate_profile_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
    allow_clean_parent_creation: bool,
) -> None:
    output_logical = Path("build/bootstrap/doom-cupidc-inputs.json")

    def materialize(
        name: str, stage: Stage, *, prepare_parent: bool
    ) -> tuple[Path, Path]:
        profile_root = behavior_root / name
        profile_root.mkdir()
        _materialize_cupidbuild_profile_behavior_root(source_root, profile_root)
        seed_root = profile_root / "seed"
        seed_root.mkdir()
        manifest_path = _materialize_behavior_seed(
            seed_inputs, seed_root, "cupidbuild-seed", stage
        )
        if prepare_parent:
            (profile_root / output_logical).parent.mkdir(parents=True)
        return profile_root, manifest_path

    stage_two_root, stage_two_manifest = materialize(
        "cupidbuild-profile-stage-three-success",
        stage_two,
        prepare_parent=not allow_clean_parent_creation,
    )
    stage_three_root, stage_three_manifest = materialize(
        "cupidbuild-profile-stage-four-success",
        stage_three,
        prepare_parent=not allow_clean_parent_creation,
    )
    stage_two_output = stage_two_root / output_logical
    stage_three_output = stage_three_root / output_logical
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            "generate-profile-manifest",
            "--seed-manifest",
            stage_two_manifest,
            "--root",
            stage_two_root,
            "--output",
            output_logical.as_posix(),
        ],
        [
            "generate-profile-manifest",
            "--seed-manifest",
            stage_three_manifest,
            "--root",
            stage_three_root,
            "--output",
            output_logical.as_posix(),
        ],
        180,
    )
    _expect_status(
        success_result,
        0,
        f"{label_prefix}CupidBuild Doom profile manifest",
    )
    if (
        success_result.stdout
        or success_result.stderr
        or not stage_two_output.parent.is_dir()
        or not stage_three_output.parent.is_dir()
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
        or json.loads(stage_two_output.read_text(encoding="utf-8")).get("schema")
        != "cupid.doom-profile-inputs.v1"
    ):
        raise BootstrapError(f"{label_prefix}CupidBuild Doom profile manifest differs")

    stage_two_failure_root, stage_two_failure_manifest = materialize(
        "cupidbuild-profile-stage-three-failure",
        stage_two,
        prepare_parent=not allow_clean_parent_creation,
    )
    stage_three_failure_root, stage_three_failure_manifest = materialize(
        "cupidbuild-profile-stage-four-failure",
        stage_three,
        prepare_parent=not allow_clean_parent_creation,
    )
    for profile_root in (stage_two_failure_root, stage_three_failure_root):
        unlisted = profile_root / "kernel" / "doom" / "unlisted.cc"
        unlisted.write_text("int unlisted;\n", encoding="ascii", newline="\n")
    stage_two_failure = stage_two_failure_root / output_logical
    stage_three_failure = stage_three_failure_root / output_logical
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            "generate-profile-manifest",
            "--seed-manifest",
            stage_two_failure_manifest,
            "--root",
            stage_two_failure_root,
            "--output",
            output_logical.as_posix(),
        ],
        [
            "generate-profile-manifest",
            "--seed-manifest",
            stage_three_failure_manifest,
            "--root",
            stage_three_failure_root,
            "--output",
            output_logical.as_posix(),
        ],
        180,
    )
    _expect_status(
        failure_result,
        1,
        f"{label_prefix}CupidBuild unlisted Doom profile source",
    )
    if (
        failure_result.stdout
        or "approved source cohort" not in failure_result.stderr
        or stage_two_failure.exists()
        or stage_three_failure.exists()
        or (stage_two_failure_root / "build").exists()
        != (not allow_clean_parent_creation)
        or (stage_three_failure_root / "build").exists()
        != (not allow_clean_parent_creation)
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild Doom profile failure behavior differs"
        )

    if not allow_clean_parent_creation:
        stage_two_missing_root, stage_two_missing_manifest = materialize(
            "cupidbuild-profile-stage-three-missing-parent",
            stage_two,
            prepare_parent=False,
        )
        stage_three_missing_root, stage_three_missing_manifest = materialize(
            "cupidbuild-profile-stage-four-missing-parent",
            stage_three,
            prepare_parent=False,
        )
        missing_parent_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupidbuild",
            [
                "generate-profile-manifest",
                "--seed-manifest",
                stage_two_missing_manifest,
                "--root",
                stage_two_missing_root,
                "--output",
                output_logical.as_posix(),
            ],
            [
                "generate-profile-manifest",
                "--seed-manifest",
                stage_three_missing_manifest,
                "--root",
                stage_three_missing_root,
                "--output",
                output_logical.as_posix(),
            ],
            180,
        )
        _expect_status(
            missing_parent_result,
            1,
            f"{label_prefix}CupidBuild missing profile parent",
        )
        if (
            missing_parent_result.stdout
            or "profile parent build component must already exist on POSIX"
            not in missing_parent_result.stderr
            or (stage_two_missing_root / "build").exists()
            or (stage_three_missing_root / "build").exists()
        ):
            raise BootstrapError(
                f"{label_prefix}CupidBuild missing profile parent behavior differs"
            )


_CUPIDBUILD_BOOTLOADER_BEHAVIOR_SOURCE = (
    "bits 16\n"
    "org 0x7c00\n"
    "start:\n"
    "    jmp done\n"
    "    nop\n"
    "done:\n"
    "    ret\n"
    "times 2560 - ($ - $$) db 0\n"
)


_CUPIDBUILD_ISO_PATTERN_BEHAVIOR_SOURCE = (
    "bits 32\norg 0\ntimes 4096 db $\n"
)


_CUPIDBUILD_SMP_BEHAVIOR_SOURCE = (
    "bits 16\n"
    "org 0x8000\n"
    "ap_start:\n"
    "    cli\n"
    "    cld\n"
    "    xor ax, ax\n"
    "    mov ds, ax\n"
    "    mov es, ax\n"
    "    mov ss, ax\n"
    "    lgdt [gdtr]\n"
    "    mov eax, cr0\n"
    "    or al, 1\n"
    "    mov cr0, eax\n"
    "    jmp dword 0x08:pm32\n"
    "times 0x100 - ($ - $$) db 0\n"
    "gdt:\n"
    "    dq 0x0000000000000000\n"
    "    dq 0x00CF9A000000FFFF\n"
    "    dq 0x00CF92000000FFFF\n"
    "gdt_end:\n"
    "times 0x120 - ($ - $$) db 0\n"
    "gdtr:\n"
    "    dw gdt_end - gdt - 1\n"
    "    dd 0x8100\n"
    "times 0x128 - ($ - $$) db 0\n"
    "apic_to_cpu_id: times 32 db 0xFF\n"
    "times 0x148 - ($ - $$) db 0\n"
    "idle_stack_tops: times 32 dd 0\n"
    "times 0x1C8 - ($ - $$) db 0\n"
    "gs_selectors: times 32 dw 0\n"
    "times 0x208 - ($ - $$) db 0\n"
    "ap_entry32_ptr: dd 0\n"
    "times 0x210 - ($ - $$) db 0\n"
    "bits 32\n"
    "pm32:\n"
    "    mov ax, 0x10\n"
    "    mov ds, ax\n"
    "    mov es, ax\n"
    "    mov fs, ax\n"
    "    mov ss, ax\n"
    "    mov eax, [0xFEE00020]\n"
    "    shr eax, 24\n"
    "    movzx eax, al\n"
    "    xor ecx, ecx\n"
    ".scan:\n"
    "    cmp byte [0x8128 + ecx], al\n"
    "    je .found\n"
    "    inc ecx\n"
    "    cmp ecx, 32\n"
    "    jb .scan\n"
    ".hang:\n"
    "    hlt\n"
    "    jmp .hang\n"
    ".found:\n"
    "    mov ax, [0x81C8 + ecx*2]\n"
    "    mov gs, ax\n"
    "    mov esp, [0x8148 + ecx*4]\n"
    "    mov eax, [0x8208]\n"
    "    call eax\n"
    "    jmp .hang\n"
    "times 4096 - ($ - $$) db 0\n"
)


def _check_cupidbuild_guarded_object_behavior(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    label_prefix: str,
) -> None:
    stage_two_manifest, stage_three_manifest = (
        _materialize_behavior_seed_pair(
            seed_inputs, behavior_root, stage_two, stage_three
        )
    )
    source_name = "toolchain/hosted/i386-linux/start.asm"
    stage_two_output = behavior_root / "stage-three-cupidbuild.o"
    stage_three_output = behavior_root / "stage-four-cupidbuild.o"
    def common_arguments(manifest: Path) -> list[str | Path]:
        return [
            "assemble-cupidasm-object",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            source_name,
        ]
    success_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *common_arguments(stage_two_manifest),
            "--output",
            stage_two_output.relative_to(source_root).as_posix(),
        ],
        [
            *common_arguments(stage_three_manifest),
            "--output",
            stage_three_output.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(success_result, 0, f"{label_prefix}CupidBuild object")
    if (
        success_result.stdout
        or success_result.stderr
        or stage_two_output.read_bytes() != stage_three_output.read_bytes()
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild object output differs"
        )
    _validate_i386_relocatable(stage_two_output)

    raw_operations = (
        "assemble-bootloader",
        "assemble-smp-trampoline",
        "assemble-iso-pattern",
    )
    raw_sources = (
        ("guarded-bootloader.asm", 2560),
        ("guarded-smp-trampoline.S", 4096),
        ("guarded-iso-pattern.asm", 4096),
    )
    raw_contents = (
        _CUPIDBUILD_BOOTLOADER_BEHAVIOR_SOURCE,
        _CUPIDBUILD_SMP_BEHAVIOR_SOURCE,
        _CUPIDBUILD_ISO_PATTERN_BEHAVIOR_SOURCE,
    )
    for operation, (fixture_name, expected_size), contents in zip(
        raw_operations, raw_sources, raw_contents, strict=True
    ):
        fixture_source = behavior_root / fixture_name
        fixture_source.write_text(
            contents,
            encoding="ascii",
            newline="\n",
        )
        stage_two_raw = behavior_root / f"stage-three-{operation}.bin"
        stage_three_raw = behavior_root / f"stage-four-{operation}.bin"
        def common_raw_arguments(manifest: Path) -> list[str | Path]:
            return [
                operation,
                "--seed-manifest",
                manifest,
                "--root",
                source_root,
                "--source",
                fixture_source.relative_to(source_root).as_posix(),
            ]
        raw_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupidbuild",
            [
                *common_raw_arguments(stage_two_manifest),
                "--output",
                stage_two_raw.relative_to(source_root).as_posix(),
            ],
            [
                *common_raw_arguments(stage_three_manifest),
                "--output",
                stage_three_raw.relative_to(source_root).as_posix(),
            ],
            180,
        )
        _expect_status(
            raw_result,
            0,
            f"{label_prefix}CupidBuild {operation}",
        )
        if (
            raw_result.stdout
            or raw_result.stderr
            or stage_two_raw.read_bytes() != stage_three_raw.read_bytes()
            or stage_two_raw.stat().st_size != expected_size
            or (
                operation == "assemble-iso-pattern"
                and stage_two_raw.read_bytes() != bytes(range(256)) * 16
            )
        ):
            raise BootstrapError(
                f"{label_prefix}CupidBuild {operation} output differs"
            )

    sentinel = b"preserved CupidBuild output\n"
    stage_two_failure = behavior_root / "stage-three-cupidbuild-failure.o"
    stage_three_failure = behavior_root / "stage-four-cupidbuild-failure.o"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    def failure_arguments(manifest: Path) -> list[str | Path]:
        return [
            "assemble-cupidasm-object",
            "--seed-manifest",
            manifest,
            "--root",
            source_root,
            "--source",
            "toolchain/missing-candidate-source.asm",
        ]
    failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidbuild",
        [
            *failure_arguments(stage_two_manifest),
            "--output",
            stage_two_failure.relative_to(source_root).as_posix(),
        ],
        [
            *failure_arguments(stage_three_manifest),
            "--output",
            stage_three_failure.relative_to(source_root).as_posix(),
        ],
        180,
    )
    _expect_status(failure_result, 1, f"{label_prefix}CupidBuild missing input")
    if (
        failure_result.stdout
        or "cupidbuild:" not in failure_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError(
            f"{label_prefix}CupidBuild failure behavior differs"
        )

    raw_sentinel = b"preserved CupidBuild raw output\n"
    stage_two_raw_failure = behavior_root / "stage-three-raw-failure.bin"
    stage_three_raw_failure = behavior_root / "stage-four-raw-failure.bin"
    raw_failures = (
        (
            "assemble-bootloader",
            "malformed-bootloader.asm",
            "bits 16\norg 0x7c00\nnop\n",
            "raw output validation failed",
        ),
        (
            "assemble-iso-pattern",
            "malformed-iso-pattern.asm",
            "bits 32\norg 0\ntimes 4096 db 0\n",
            "ISO pattern differs",
        ),
    )
    for operation, fixture_name, contents, diagnostic in raw_failures:
        malformed_source = behavior_root / fixture_name
        malformed_source.write_text(contents, encoding="ascii", newline="\n")
        stage_two_raw_failure.write_bytes(raw_sentinel)
        stage_three_raw_failure.write_bytes(raw_sentinel)
        def raw_failure_arguments(manifest: Path) -> list[str | Path]:
            return [
                operation,
                "--seed-manifest",
                manifest,
                "--root",
                source_root,
                "--source",
                malformed_source.relative_to(source_root).as_posix(),
            ]
        malformed_raw_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupidbuild",
            [
                *raw_failure_arguments(stage_two_manifest),
                "--output",
                stage_two_raw_failure.relative_to(source_root).as_posix(),
            ],
            [
                *raw_failure_arguments(stage_three_manifest),
                "--output",
                stage_three_raw_failure.relative_to(source_root).as_posix(),
            ],
            180,
        )
        _expect_status(
            malformed_raw_result, 1, f"{label_prefix}CupidBuild {operation}"
        )
        if (
            malformed_raw_result.stdout
            or diagnostic not in malformed_raw_result.stderr
            or stage_two_raw_failure.read_bytes() != raw_sentinel
            or stage_three_raw_failure.read_bytes() != raw_sentinel
        ):
            raise BootstrapError(
                f"{label_prefix}CupidBuild raw failure behavior differs"
            )


def _run_native_windows_behavior_checks(
    runner: ToolRunner,
    output_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    native_plan: dict[str, object],
    seed_inputs: SeedInputs,
    linux_seed_inputs: SeedInputs,
    profile_source_root: Path | None = None,
) -> dict[str, int]:
    behavior_root = output_root / "behavior"
    behavior_root.mkdir()
    tool_names = _plan_tool_names(
        stage_two.tools, "native Windows behavior stage-two"
    )
    if set(stage_three.tools) != set(tool_names):
        raise BootstrapError(
            "native Windows behavior stage-three tool inventory differs"
        )

    for tool_name in tool_names:
        help_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            tool_name,
            ["--help"],
        )
        _expect_status(
            help_result, 0, f"native Windows {tool_name} help"
        )
        if (
            "usage:" not in help_result.stdout.casefold()
            or help_result.stderr
        ):
            raise BootstrapError(
                f"native Windows {tool_name} help output differs"
            )

        failure_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            tool_name,
            ["--definitely-invalid-option"],
        )
        _expect_status(
            failure_result,
            2,
            f"native Windows {tool_name} invalid option",
        )
        if (
            failure_result.stdout
            or "usage:" not in failure_result.stderr.casefold()
        ):
            raise BootstrapError(
                f"native Windows {tool_name} failure output differs"
            )

    _check_candidate_image_certification_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        "native Windows ",
    )

    behavior_linux_plan = _checkout_build_plan(
        _require_object(linux_seed_inputs.manifest.get("build_plan"), "build_plan"),
        include_sdk_verifier=CUPIDBUILD_SDK_SOURCE_NAME in native_plan["links"]["cupidbuild"],
    )
    behavior_profile = _windows_plan_configuration(native_plan)
    behavior_utf8 = behavior_profile.utf8
    behavior_long_paths = behavior_profile.long_paths
    behavior_user_link_aliases = behavior_profile.user_link_aliases
    behavior_source_snapshot = capture_source_snapshot(
        output_root, behavior_linux_plan, windows_utf8=behavior_utf8,
        windows_long_paths=behavior_long_paths,
        windows_user_link_aliases=behavior_user_link_aliases,
        windows_observer_workers=behavior_profile.observer_workers,
    )
    behavior_seed_inputs = _retarget_native_windows_behavior_seed(
        seed_inputs, _build_plan_sha256(native_plan),
        behavior_linux_plan, behavior_source_snapshot,
        utf8=behavior_utf8, long_paths=behavior_long_paths,
        user_link_aliases=behavior_user_link_aliases,
        observer_workers=behavior_profile.observer_workers,
        parent_plan_seed=linux_seed_inputs,
    )
    if seed_inputs.behavior_release is not None:
        behavior_seed_inputs = seed_inputs

    _check_cupidbuild_cupidobj_runner_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    _check_cupidbuild_cupidc_runner_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    _check_cupidbuild_compile_kernel_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    _check_cupidbuild_embed_jpeg_behavior(
        runner,
        output_root,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    _check_cupidbuild_generate_ksyms_behavior(
        runner,
        output_root,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        dict(linux_seed_inputs.artifact_bytes)["cupidbuild"],
        "native Windows ",
    )

    _check_cupidbuild_flatten_kernel_behavior(
        runner,
        output_root,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    if profile_source_root is None:
        raise BootstrapError(
            "native Windows profile behavior source root is unavailable"
        )
    _check_cupidbuild_compile_doom_behavior(
        runner, profile_source_root, behavior_root, stage_two, stage_three,
        behavior_seed_inputs, "native Windows ",
    )
    _check_cupidbuild_compile_production_behavior(
        runner, behavior_root, stage_two, stage_three, behavior_seed_inputs, "native Windows ",
    )
    _check_cupidbuild_compile_user_behavior(
        runner, behavior_root, stage_two, stage_three, behavior_seed_inputs, "native Windows ",
    )
    _check_cupidbuild_user_abi_behavior(
        runner, profile_source_root, behavior_root, stage_two, stage_three, "native Windows ",
    )

    _check_cupidbuild_generate_profile_behavior(
        runner,
        profile_source_root,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
        True,
    )

    _check_cupidbuild_guarded_object_behavior(
        runner,
        output_root,
        behavior_root,
        stage_two,
        stage_three,
        behavior_seed_inputs,
        "native Windows ",
    )

    valid_source = behavior_root / "valid.cc"
    valid_source.write_text(
        "int native_fixed_point_value(int value) { return value + 17; }\n",
        encoding="ascii",
        newline="\n",
    )
    stage_two_object = behavior_root / "stage-three-valid.o"
    stage_three_object = behavior_root / "stage-four-valid.o"
    compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        ["-c", valid_source, "-o", stage_two_object],
        ["-c", valid_source, "-o", stage_three_object],
        120,
    )
    _expect_status(compile_result, 0, "native Windows CupidC source")
    if (
        compile_result.stdout
        or compile_result.stderr
        or stage_two_object.read_bytes()
        != stage_three_object.read_bytes()
    ):
        raise BootstrapError("native Windows CupidC output differs")
    _validate_i386_relocatable(stage_two_object)

    _check_assembly_conditionals_behavior(
        runner, behavior_root, stage_two, stage_three,
    )

    assembly_source = behavior_root / "valid.asm"
    assembly_source.write_text(
        "BITS 16\nORG 0x7c00\nmov ax, 0x1234\nret\n",
        encoding="ascii",
        newline="\n",
    )
    stage_two_binary = behavior_root / "stage-three-valid.bin"
    stage_three_binary = behavior_root / "stage-four-valid.bin"
    assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        ["-f", "bin", assembly_source, "-o", stage_two_binary],
        ["-f", "bin", assembly_source, "-o", stage_three_binary],
        60,
    )
    _expect_status(assembly_result, 0, "native Windows CupidASM source")
    if (
        assembly_result.stdout
        or assembly_result.stderr
        or stage_two_binary.read_bytes() != b"\xb8\x34\x12\xc3"
        or stage_three_binary.read_bytes()
        != stage_two_binary.read_bytes()
    ):
        raise BootstrapError("native Windows CupidASM output differs")

    disassembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--raw",
            "--mode",
            "16",
            "--base",
            "0x7c00",
            stage_two_binary,
        ],
        [
            "--raw",
            "--mode",
            "16",
            "--base",
            "0x7c00",
            stage_three_binary,
        ],
        60,
    )
    _expect_status(
        disassembly_result, 0, "native Windows CupidDis input"
    )
    if (
        "mov ax, 0x1234" not in disassembly_result.stdout
        or disassembly_result.stderr
    ):
        raise BootstrapError("native Windows CupidDis output differs")

    unowned_relocation = behavior_root / "unowned-relocation.o"
    unowned_relocation.write_bytes(_unowned_relocation_object_payload())
    relocation_ownership_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--require-known", unowned_relocation],
        ["--require-known", unowned_relocation],
    )
    _expect_status(
        relocation_ownership_result,
        1,
        "native Windows CupidDis relocation ownership",
    )
    if (
        relocation_ownership_result.stdout
        or "1 of 1 executable relocations unmatched"
        not in relocation_ownership_result.stderr
    ):
        raise BootstrapError(
            "native Windows CupidDis relocation ownership differs"
        )

    _check_relocatable_local_target_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "native Windows ",
    )
    _check_executable_local_target_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "native Windows ",
    )
    _check_executable_code_anchor_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "native Windows ",
    )

    asset = behavior_root / "asset.bin"
    asset.write_bytes(b"native-windows-fixed-point")
    stage_two_wrapped = behavior_root / "stage-three-wrapped.o"
    stage_three_wrapped = behavior_root / "stage-four-wrapped.o"
    wrap_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap",
            asset,
            "--stem",
            "native_windows_fixed_point",
            "-o",
            stage_two_wrapped,
        ],
        [
            "wrap",
            asset,
            "--stem",
            "native_windows_fixed_point",
            "-o",
            stage_three_wrapped,
        ],
        60,
    )
    _expect_status(wrap_result, 0, "native Windows CupidObj input")
    if (
        wrap_result.stdout
        or wrap_result.stderr
        or stage_two_wrapped.read_bytes()
        != stage_three_wrapped.read_bytes()
    ):
        raise BootstrapError("native Windows CupidObj output differs")
    _validate_i386_relocatable(stage_two_wrapped)

    stage_two_linked = behavior_root / "stage-three-relinked.exe"
    stage_three_linked = behavior_root / "stage-four-relinked.exe"
    raw_links = _require_object(
        native_plan.get("links"), "Windows build plan links"
    )
    link_order = [
        str(name)
        for name in _require_list(
            raw_links.get("cupidasm"),
            "Windows build plan links: cupidasm",
        )
    ]
    link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        _windows_link_arguments(
            "cupidasm",
            stage_two_linked,
            stage_two.objects,
            link_order,
            utf8=behavior_utf8,
            long_paths=behavior_long_paths,
            user_link_aliases=behavior_user_link_aliases,
        ),
        _windows_link_arguments(
            "cupidasm",
            stage_three_linked,
            stage_three.objects,
            link_order,
            utf8=behavior_utf8,
            long_paths=behavior_long_paths,
            user_link_aliases=behavior_user_link_aliases,
        ),
        180,
    )
    _expect_status(link_result, 0, "native Windows CupidLD input")
    if (
        link_result.stdout
        or link_result.stderr
        or stage_two_linked.read_bytes()
        != stage_two.tools["cupidasm"].read_bytes()
        or stage_three_linked.read_bytes()
        != stage_three.tools["cupidasm"].read_bytes()
    ):
        raise BootstrapError("native Windows CupidLD output differs")
    _validate_static_i386_pe32(
        stage_two_linked,
        int(EXPECTED_WINDOWS_TARGET["entry"]),
        _windows_utf8_imports("cupidasm", long_paths=behavior_long_paths,
            user_link_aliases=behavior_user_link_aliases) if behavior_utf8 else _windows_imports("cupidasm"),
    )

    return {
        "failure_cases": len(tool_names) + 48,
        "help_cases": len(tool_names) + 1,
        "success_cases": len(tool_names) + 54,
    }


def _build_windows_tool_image(
    runner: ToolRunner,
    source_root: Path,
    behavior_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    tool_name: str,
    link_objects: Sequence[str],
    windows_imports: Sequence[tuple[str, str, str]],
    stage_two_start: Path,
    stage_three_start: Path,
    stage_two_runtime: Path,
    stage_three_runtime: Path,
    stage_two_host_adapter: Path,
    stage_three_host_adapter: Path,
    stage_two_extra_objects: dict[str, Path],
    stage_three_extra_objects: dict[str, Path],
) -> tuple[Path, Path, dict[str, object]]:
    windows_sources = {
        "cupidasm": ("cupidasm_main",),
        "cupidc": ("cupidc_main",),
        "cupidld": ("cupidld_main",),
        "cupidobj": ("cupidobj_main",),
    }
    replacement_names = windows_sources.get(tool_name, ())
    stage_two_replacements = {
        "ctool_host": stage_two_host_adapter,
        **stage_two_extra_objects,
    }
    stage_three_replacements = {
        "ctool_host": stage_three_host_adapter,
        **stage_three_extra_objects,
    }
    compile_artifacts: dict[str, Path] = {
        "stage-three-ctool_host": stage_two_host_adapter,
        "stage-four-ctool_host": stage_three_host_adapter,
        **{
            f"stage-three-{name}": path
            for name, path in stage_two_extra_objects.items()
        },
        **{
            f"stage-four-{name}": path
            for name, path in stage_three_extra_objects.items()
        },
    }
    for source_name in replacement_names:
        stage_two_object = behavior_root / (
            f"stage-three-windows-{tool_name}-{source_name}.o"
        )
        stage_three_object = behavior_root / (
            f"stage-four-windows-{tool_name}-{source_name}.o"
        )
        compile_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupidc",
            [
                "--root",
                source_root,
                "-D",
                "_WIN32=1",
                "-c",
                f"/toolchain/{source_name}.cc",
                "-I",
                "/toolchain",
                "--include-angle",
                "/toolchain/hosted/i386-linux/include",
                "-o",
                _logical_path(source_root, stage_two_object),
            ],
            [
                "--root",
                source_root,
                "-D",
                "_WIN32=1",
                "-c",
                f"/toolchain/{source_name}.cc",
                "-I",
                "/toolchain",
                "--include-angle",
                "/toolchain/hosted/i386-linux/include",
                "-o",
                _logical_path(source_root, stage_three_object),
            ],
            360,
        )
        _expect_status(
            compile_result, 0, f"CupidC Windows {tool_name} {source_name}"
        )
        if (
            compile_result.stdout
            or compile_result.stderr
            or stage_two_object.read_bytes() != stage_three_object.read_bytes()
        ):
            raise BootstrapError(
                f"CupidC Windows {tool_name} {source_name} differs"
            )
        _validate_i386_relocatable(stage_two_object)
        stage_two_replacements[source_name] = stage_two_object
        stage_three_replacements[source_name] = stage_three_object
        compile_artifacts[f"stage-three-{source_name}"] = stage_two_object
        compile_artifacts[f"stage-four-{source_name}"] = stage_three_object

    import_selectors = tuple(
        f"{slot}={library}:{procedure}"
        for slot, library, procedure in windows_imports
    )
    stage_two_image = behavior_root / f"stage-three-{tool_name}.exe"
    stage_three_image = behavior_root / f"stage-four-{tool_name}.exe"

    def link_arguments(
        image: Path,
        stage: Stage,
        start: Path,
        runtime: Path,
        replacements: dict[str, Path],
        selectors: Sequence[str],
    ) -> list[str | Path]:
        arguments: list[str | Path] = [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
        ]
        for selector in selectors:
            arguments.extend(("--import", selector))
        arguments.extend(("-o", image, start))
        for name in link_objects:
            arguments.append(
                replacements[name]
                if name in replacements
                else stage.objects[name]
            )
        arguments.append(runtime)
        return arguments

    link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        link_arguments(
            stage_two_image,
            stage_two,
            stage_two_start,
            stage_two_runtime,
            stage_two_replacements,
            tuple(reversed(import_selectors)),
        ),
        link_arguments(
            stage_three_image,
            stage_three,
            stage_three_start,
            stage_three_runtime,
            stage_three_replacements,
            import_selectors,
        ),
        180,
    )
    _expect_status(link_result, 0, f"CupidLD Windows {tool_name}")
    if (
        link_result.stdout
        or link_result.stderr
        or stage_two_image.read_bytes() != stage_three_image.read_bytes()
    ):
        raise BootstrapError(f"Cupid-built Windows {tool_name} differs")
    _validate_static_i386_pe32(
        stage_two_image,
        0x00401000,
        (("KERNEL32.dll", tuple(item[2] for item in windows_imports)),),
    )
    compile_artifacts["stage-three-image"] = stage_two_image
    compile_artifacts["stage-four-image"] = stage_three_image
    return stage_two_image, stage_three_image, _artifact_inventory(
        compile_artifacts
    )


def _profile_snapshot_payload(
    schema: str,
    profiles: Sequence[tuple[str, Sequence[str], Sequence[str]]],
    inputs: Sequence[tuple[str, bytes]],
) -> bytes:
    payload = bytearray(b"CUPROF1\0")

    def append_u32(value: int) -> None:
        payload.extend(struct.pack("<I", value))

    def append_bytes(value: bytes) -> None:
        append_u32(len(value))
        payload.extend(value)

    def append_text(value: str) -> None:
        append_bytes(value.encode("ascii"))

    append_text(schema)
    append_u32(len(profiles))
    for name, headers, sources in profiles:
        append_text(name)
        append_u32(len(headers))
        for path in headers:
            append_text(path)
        append_u32(len(sources))
        for path in sources:
            append_text(path)
    append_u32(len(inputs))
    for path, contents in inputs:
        append_text(path)
        append_bytes(contents)
    return bytes(payload)


def _unowned_relocation_object_payload() -> bytes:
    section_names = (
        b"\0.text\0.rel.text\0.symtab\0.strtab\0.shstrtab\0"
    )
    symbol_names = b"\0target\0"
    text = bytes.fromhex("b8 00 00 00 00 c3")
    text_offset = 64
    relocation_offset = (text_offset + len(text) + 3) & ~3
    symbol_offset = relocation_offset + 8
    string_offset = symbol_offset + 32
    names_offset = string_offset + len(symbol_names)
    section_offset = (names_offset + len(section_names) + 3) & ~3
    image = bytearray(section_offset + 6 * 40)
    image[0:16] = b"\x7fELF\x01\x01\x01" + bytes(9)
    struct.pack_into(
        "<HHIIIIIHHHHHH",
        image,
        16,
        1,
        3,
        1,
        0,
        0,
        section_offset,
        0,
        52,
        0,
        0,
        40,
        6,
        5,
    )
    image[text_offset : text_offset + len(text)] = text
    struct.pack_into("<II", image, relocation_offset, 0, (1 << 8) | 1)
    struct.pack_into(
        "<IIIBBH", image, symbol_offset + 16, 1, 0, 0, 0x10, 0, 0
    )
    image[string_offset : string_offset + len(symbol_names)] = symbol_names
    image[names_offset : names_offset + len(section_names)] = section_names
    sections = (
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 0x6, 0, text_offset, len(text), 0, 0, 16, 0),
        (7, 9, 0, 0, relocation_offset, 8, 3, 1, 4, 8),
        (17, 2, 0, 0, symbol_offset, 32, 4, 1, 4, 16),
        (25, 3, 0, 0, string_offset, len(symbol_names), 0, 0, 1, 0),
        (
            33,
            3,
            0,
            0,
            names_offset,
            len(section_names),
            0,
            0,
            1,
            0,
        ),
    )
    for index, section in enumerate(sections):
        struct.pack_into(
            "<IIIIIIIIII",
            image,
            section_offset + index * 40,
            *section,
        )
    return bytes(image)


def _local_target_object_payload(displacement: int) -> bytes:
    section_names = (
        b"\0.text\0.rel.text\0.symtab\0.strtab\0.shstrtab\0"
    )
    symbol_names = b"\0external\0"
    text = bytes.fromhex("e8 fc ff ff ff eb") + bytes(
        (displacement & 0xFF,)
    ) + bytes.fromhex("b8 00 00 00 00 c3")
    text_offset = 64
    relocation_offset = (text_offset + len(text) + 3) & ~3
    symbol_offset = relocation_offset + 8
    string_offset = symbol_offset + 32
    names_offset = string_offset + len(symbol_names)
    section_offset = (names_offset + len(section_names) + 3) & ~3
    image = bytearray(section_offset + 6 * 40)
    image[0:16] = b"\x7fELF\x01\x01\x01" + bytes(9)
    struct.pack_into(
        "<HHIIIIIHHHHHH",
        image,
        16,
        1,
        3,
        1,
        0,
        0,
        section_offset,
        0,
        52,
        0,
        0,
        40,
        6,
        5,
    )
    image[text_offset : text_offset + len(text)] = text
    struct.pack_into(
        "<II", image, relocation_offset, 1, (1 << 8) | 2
    )
    struct.pack_into(
        "<IIIBBH", image, symbol_offset + 16, 1, 0, 0, 0x10, 0, 0
    )
    image[string_offset : string_offset + len(symbol_names)] = symbol_names
    image[names_offset : names_offset + len(section_names)] = section_names
    sections = (
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 0x6, 0, text_offset, len(text), 0, 0, 16, 0),
        (7, 9, 0, 0, relocation_offset, 8, 3, 1, 4, 8),
        (17, 2, 0, 0, symbol_offset, 32, 4, 1, 4, 16),
        (
            25,
            3,
            0,
            0,
            string_offset,
            len(symbol_names),
            0,
            0,
            1,
            0,
        ),
        (
            33,
            3,
            0,
            0,
            names_offset,
            len(section_names),
            0,
            0,
            1,
            0,
        ),
    )
    for index, section in enumerate(sections):
        struct.pack_into(
            "<IIIIIIIIII",
            image,
            section_offset + index * 40,
            *section,
        )
    return bytes(image)


def _local_target_executable_payload(displacement: int) -> bytes:
    text = bytes.fromhex("eb") + bytes((displacement & 0xFF,)) + bytes.fromhex(
        "b8 00 00 00 00 c3"
    )
    text_offset = 84
    image = bytearray(text_offset + len(text))
    image[:7] = b"\x7fELF\x01\x01\x01"
    struct.pack_into(
        "<HHIIIIIHHHHHH",
        image,
        16,
        2,
        3,
        1,
        0x00400000,
        52,
        0,
        0,
        52,
        32,
        1,
        0,
        0,
        0,
    )
    struct.pack_into(
        "<IIIIIIII",
        image,
        52,
        1,
        text_offset,
        0x00400000,
        0x00400000,
        len(text),
        len(text),
        5,
        1,
    )
    image[text_offset:] = text
    return bytes(image)


def _code_anchor_executable_payload(
    *, entry: int = 0x00400000, alias: int = 0x00400000
) -> bytes:
    text = bytes.fromhex("b8 78 56 34 12 c3")
    symbol_names = b"\0entry\0alias\0ignored\0\0"
    section_names = b"\0.text\0.symtab\0.strtab\0.shstrtab\0\0"
    section_headers = 212
    image = bytearray(section_headers + 5 * 40)
    image[:7] = b"\x7fELF\x01\x01\x01"
    struct.pack_into(
        "<HHIIIIIHHHHHH",
        image,
        16,
        2,
        3,
        1,
        entry,
        52,
        section_headers,
        0,
        52,
        32,
        1,
        40,
        5,
        4,
    )
    struct.pack_into(
        "<IIIIIIII",
        image,
        52,
        1,
        84,
        0x00400000,
        0x00400000,
        len(text),
        8,
        5,
        4,
    )
    image[84:90] = text
    image[90 : 90 + len(symbol_names)] = symbol_names
    struct.pack_into(
        "<IIIBBH", image, 128, 1, 0x00400000, len(text), 0x12, 0, 1
    )
    struct.pack_into("<IIIBBH", image, 144, 7, alias, 0, 0x12, 0, 1)
    struct.pack_into(
        "<IIIBBH", image, 160, 13, 0x00400001, 1, 0x11, 0, 1
    )
    image[176 : 176 + len(section_names)] = section_names
    sections = (
        (0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
        (1, 1, 6, 0x00400000, 84, len(text), 0, 0, 4, 0),
        (7, 2, 0, 0, 112, 64, 3, 1, 4, 16),
        (15, 3, 0, 0, 90, len(symbol_names), 0, 0, 1, 0),
        (23, 3, 0, 0, 176, len(section_names), 0, 0, 1, 0),
    )
    for index, section in enumerate(sections):
        struct.pack_into(
            "<IIIIIIIIII",
            image,
            section_headers + index * 40,
            *section,
        )
    return bytes(image)


def _check_relocatable_local_target_behavior(
    runner: ToolRunner,
    stage_two: Stage,
    stage_three: Stage,
    behavior_root: Path,
    label_prefix: str,
) -> None:
    local_target_object = behavior_root / "valid-local-target.o"
    local_target_object.write_bytes(_local_target_object_payload(5))
    local_target_arguments: list[str | Path] = [
        "--require-known",
        "--require-local-targets",
        local_target_object,
    ]
    object_local_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        local_target_arguments,
        local_target_arguments,
    )
    _expect_status(
        object_local_target_result,
        0,
        f"{label_prefix}CupidDis relocatable local target",
    )
    if object_local_target_result.stdout or object_local_target_result.stderr:
        raise BootstrapError(
            f"{label_prefix}CupidDis relocatable local target output differs"
        )

    invalid_local_target_object = behavior_root / "invalid-local-target.o"
    invalid_local_target_object.write_bytes(_local_target_object_payload(1))
    invalid_object_local_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--require-known",
            "--require-local-targets",
            invalid_local_target_object,
        ],
    )
    _expect_status(
        invalid_object_local_target_result,
        1,
        f"{label_prefix}CupidDis invalid relocatable local target",
    )
    if (
        invalid_object_local_target_result.stdout
        or "1 of 1 direct relative targets invalid"
        not in invalid_object_local_target_result.stderr
        or "1 mid-instruction"
        not in invalid_object_local_target_result.stderr
    ):
        raise BootstrapError(
            f"{label_prefix}CupidDis invalid relocatable target output differs"
        )


def _check_executable_local_target_behavior(
    runner: ToolRunner,
    stage_two: Stage,
    stage_three: Stage,
    behavior_root: Path,
    label_prefix: str,
) -> None:
    local_target_executable = behavior_root / "valid-linked-local-target.elf"
    local_target_executable.write_bytes(_local_target_executable_payload(5))
    local_target_arguments: list[str | Path] = [
        "--require-known",
        "--require-local-targets",
        local_target_executable,
    ]
    executable_local_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        local_target_arguments,
        local_target_arguments,
    )
    _expect_status(
        executable_local_target_result,
        0,
        f"{label_prefix}CupidDis linked local target",
    )
    if (
        executable_local_target_result.stdout
        or executable_local_target_result.stderr
    ):
        raise BootstrapError(
            f"{label_prefix}CupidDis linked local target output differs"
        )

    invalid_local_target_executable = (
        behavior_root / "invalid-linked-local-target.elf"
    )
    invalid_local_target_executable.write_bytes(
        _local_target_executable_payload(1)
    )
    invalid_executable_local_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--require-known",
            "--require-local-targets",
            invalid_local_target_executable,
        ],
    )
    _expect_status(
        invalid_executable_local_target_result,
        1,
        f"{label_prefix}CupidDis invalid linked local target",
    )
    if (
        invalid_executable_local_target_result.stdout
        or "1 of 1 direct relative targets invalid"
        not in invalid_executable_local_target_result.stderr
        or "1 mid-instruction"
        not in invalid_executable_local_target_result.stderr
    ):
        raise BootstrapError(
            f"{label_prefix}CupidDis invalid linked target output differs"
        )


def _check_executable_code_anchor_behavior(
    runner: ToolRunner,
    stage_two: Stage,
    stage_three: Stage,
    behavior_root: Path,
    label_prefix: str,
) -> None:
    valid_executable = behavior_root / "valid-linked-code-anchors.elf"
    valid_executable.write_bytes(_code_anchor_executable_payload())
    arguments: list[str | Path] = [
        "--require-known",
        "--require-code-anchors",
        valid_executable,
    ]
    valid_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        arguments,
        arguments,
    )
    _expect_status(
        valid_result,
        0,
        f"{label_prefix}CupidDis executable code anchors",
    )
    if valid_result.stdout or valid_result.stderr:
        raise BootstrapError(
            f"{label_prefix}CupidDis executable code anchor output differs"
        )

    invalid_executable = behavior_root / "invalid-linked-code-anchors.elf"
    invalid_executable.write_bytes(
        _code_anchor_executable_payload(entry=0x00400001)
    )
    invalid_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--require-known",
            "--require-code-anchors",
            invalid_executable,
        ],
    )
    _expect_status(
        invalid_result,
        1,
        f"{label_prefix}CupidDis invalid executable code anchor",
    )
    invalid_display_path = runner.display_argument(
        stage_two.tools["cupiddis"], invalid_executable
    )
    expected_invalid_stderr = (
        f"cupiddis: {invalid_display_path}: code anchor check failed: "
        "1 of 3 code anchors invalid (0 outside file-backed executable "
        "code, 1 mid-instruction)\n"
    )
    if (
        invalid_result.stdout
        or invalid_result.stderr != expected_invalid_stderr
    ):
        raise BootstrapError(
            f"{label_prefix}CupidDis invalid code anchor output differs"
        )


def _run_behavior_checks(
    runner: ToolRunner,
    source_root: Path,
    output_root: Path,
    stage_two: Stage,
    stage_three: Stage,
    seed_inputs: SeedInputs,
    evidence_out: dict[str, object] | None = None,
    profile_source_root: Path | None = None,
) -> dict[str, int]:
    behavior_root = output_root / "behavior"
    behavior_root.mkdir()
    tool_names = _plan_tool_names(stage_two.tools, "behavior stage-two")
    if set(stage_three.tools) != set(tool_names):
        raise BootstrapError("behavior stage-three tool inventory differs")
    for tool_name in tool_names:
        help_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            tool_name,
            ["--help"],
        )
        _expect_status(help_result, 0, f"{tool_name} help")
        if not help_result.stdout or help_result.stderr:
            raise BootstrapError(f"{tool_name} help output differs")
        if tool_name == "cupidobj":
            for operation in (
                "wrap-jpeg",
                "disk-template",
                "iso-fixture",
                "profile-manifest",
            ):
                if operation not in help_result.stdout:
                    raise BootstrapError(
                        f"cupidobj help omits {operation}"
                    )
        if tool_name == "cupidld" and "i386pe" not in help_result.stdout:
            raise BootstrapError("cupidld help omits i386pe")

    _check_candidate_image_certification_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        "",
    )

    _check_cupidbuild_cupidobj_runner_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    _check_cupidbuild_cupidc_runner_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    _check_cupidbuild_compile_kernel_behavior(
        runner,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    _check_cupidbuild_embed_jpeg_behavior(
        runner,
        source_root,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    _check_cupidbuild_generate_ksyms_behavior(
        runner,
        source_root,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        dict(seed_inputs.artifact_bytes)["cupidbuild"],
        "",
    )

    _check_cupidbuild_flatten_kernel_behavior(
        runner,
        source_root,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    if profile_source_root is None:
        raise BootstrapError("profile behavior source root is unavailable")
    _check_cupidbuild_compile_doom_behavior(
        runner, profile_source_root, behavior_root, stage_two, stage_three,
        seed_inputs, "",
    )
    _check_cupidbuild_compile_production_behavior(
        runner, behavior_root, stage_two, stage_three, seed_inputs, "",
    )
    _check_cupidbuild_compile_user_behavior(
        runner, behavior_root, stage_two, stage_three, seed_inputs, "",
    )
    _check_cupidbuild_user_abi_behavior(
        runner, profile_source_root, behavior_root, stage_two, stage_three, "",
    )

    _check_cupidbuild_generate_profile_behavior(
        runner,
        profile_source_root,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
        False,
    )

    _check_cupidbuild_guarded_object_behavior(
        runner,
        source_root,
        behavior_root,
        stage_two,
        stage_three,
        seed_inputs,
        "",
    )

    valid_source = behavior_root / "valid.c"
    invalid_source = behavior_root / "invalid.c"
    valid_source.write_text(
        "int fixed_point_value(int value) { return value + 17; }\n",
        encoding="utf-8",
        newline="\n",
    )
    invalid_source.write_text(
        "int fixed_point_broken( {\n",
        encoding="utf-8",
        newline="\n",
    )
    stage_two_valid = behavior_root / "stage-three-valid.o"
    stage_three_valid = behavior_root / "stage-four-valid.o"
    compiler_root_arguments: list[str | Path] = [
        "--root",
        behavior_root,
        "-c",
        "/valid.c",
    ]
    valid_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [*compiler_root_arguments, "-o", "/stage-three-valid.o"],
        [*compiler_root_arguments, "-o", "/stage-four-valid.o"],
    )
    _expect_status(valid_result, 0, "CupidC valid source")
    if valid_result.stdout or valid_result.stderr:
        raise BootstrapError("CupidC valid-source output differs")
    if stage_two_valid.read_bytes() != stage_three_valid.read_bytes():
        raise BootstrapError("CupidC behavior object differs across stages")
    _validate_i386_relocatable(stage_two_valid)

    sentinel = b"fixed-point-failure-sentinel"
    stage_two_failure = behavior_root / "stage-three-failure.o"
    stage_three_failure = behavior_root / "stage-four-failure.o"
    stage_two_failure.write_bytes(sentinel)
    stage_three_failure.write_bytes(sentinel)
    invalid_root_arguments: list[str | Path] = [
        "--root",
        behavior_root,
        "-c",
        "/invalid.c",
    ]
    invalid_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [*invalid_root_arguments, "-o", "/stage-three-failure.o"],
        [*invalid_root_arguments, "-o", "/stage-four-failure.o"],
    )
    _expect_status(invalid_result, 1, "CupidC invalid source")
    if (
        invalid_result.stdout
        or "/invalid.c:1:" not in invalid_result.stderr
        or stage_two_failure.read_bytes() != sentinel
        or stage_three_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidC failure behavior differs")

    _check_assembly_conditionals_behavior(
        runner, behavior_root, stage_two, stage_three,
    )

    assembly_source = behavior_root / "fixed-point.asm"
    stage_two_binary = behavior_root / "stage-three.bin"
    stage_three_binary = behavior_root / "stage-four.bin"
    assembly_source.write_text(
        "BITS 16\n"
        "ORG 0x7c00\n"
        "start:\n"
        "    jmp finished\n"
        "    mov ax, 0x1234\n"
        "finished:\n"
        "    ret\n",
        encoding="utf-8",
        newline="\n",
    )
    assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        ["-f", "bin", assembly_source, "-o", stage_two_binary],
        ["-f", "bin", assembly_source, "-o", stage_three_binary],
    )
    _expect_status(assembly_result, 0, "CupidASM raw assembly")
    if (
        assembly_result.stdout
        or assembly_result.stderr
        or stage_two_binary.read_bytes() != b"\xeb\x03\xb8\x34\x12\xc3"
        or stage_three_binary.read_bytes() != stage_two_binary.read_bytes()
    ):
        raise BootstrapError("CupidASM raw output differs")

    disassembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--raw",
            "--mode",
            "16",
            "--base",
            "0x7c00",
            stage_two_binary,
        ],
        [
            "--raw",
            "--mode",
            "16",
            "--base",
            "0x7c00",
            stage_three_binary,
        ],
    )
    _expect_status(disassembly_result, 0, "CupidDis raw inspection")
    if (
        "mov ax, 0x1234" not in disassembly_result.stdout
        or disassembly_result.stderr
    ):
        raise BootstrapError("CupidDis raw report differs")

    local_target_arguments: list[str | Path] = [
        "--require-known",
        "--require-local-targets",
        "--raw",
        "--mode",
        "16",
        "--base",
        "0x7c00",
    ]
    local_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [*local_target_arguments, stage_two_binary],
        [*local_target_arguments, stage_three_binary],
    )
    _expect_status(local_target_result, 0, "CupidDis local target inspection")
    if local_target_result.stdout or local_target_result.stderr:
        raise BootstrapError("CupidDis local target success output differs")

    invalid_target_binary = behavior_root / "invalid-target.bin"
    invalid_target_binary.write_bytes(b"\xeb\x7f")
    invalid_target_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [*local_target_arguments, invalid_target_binary],
    )
    _expect_status(invalid_target_result, 1, "CupidDis invalid local target")
    if (
        invalid_target_result.stdout
        or "1 of 1 direct relative targets invalid"
        not in invalid_target_result.stderr
        or "1 outside image" not in invalid_target_result.stderr
    ):
        raise BootstrapError("CupidDis local target failure output differs")

    asset = behavior_root / "asset.jpg"
    stage_two_wrapped = behavior_root / "stage-three-wrapped.o"
    stage_three_wrapped = behavior_root / "stage-four-wrapped.o"
    asset.write_bytes(_CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD)
    wrap_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap",
            asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_two_wrapped,
        ],
        [
            "wrap",
            asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_three_wrapped,
        ],
    )
    _expect_status(wrap_result, 0, "CupidObj binary wrap")
    if (
        wrap_result.stdout
        or wrap_result.stderr
        or stage_two_wrapped.read_bytes()
        != stage_three_wrapped.read_bytes()
    ):
        raise BootstrapError("CupidObj binary wrap differs")
    _validate_i386_relocatable(stage_two_wrapped)

    stage_two_jpeg = behavior_root / "stage-three-jpeg.o"
    stage_three_jpeg = behavior_root / "stage-four-jpeg.o"
    jpeg_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap-jpeg",
            asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_two_jpeg,
        ],
        [
            "wrap-jpeg",
            asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_three_jpeg,
        ],
    )
    _expect_status(jpeg_result, 0, "CupidObj JPEG wrap")
    if (
        jpeg_result.stdout
        or jpeg_result.stderr
        or stage_two_jpeg.read_bytes() != stage_three_jpeg.read_bytes()
        or stage_two_jpeg.read_bytes() != stage_two_wrapped.read_bytes()
    ):
        raise BootstrapError("CupidObj JPEG wrap differs")
    _validate_i386_relocatable(stage_two_jpeg)

    progressive_asset = behavior_root / "progressive.jpg"
    stage_two_jpeg_failure = behavior_root / "stage-three-jpeg-failure.o"
    stage_three_jpeg_failure = behavior_root / "stage-four-jpeg-failure.o"
    progressive_asset.write_bytes(
        _CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD[:3]
        + b"\xc2"
        + _CUPIDBUILD_JPEG_BEHAVIOR_PAYLOAD[4:]
    )
    stage_two_jpeg_failure.write_bytes(sentinel)
    stage_three_jpeg_failure.write_bytes(sentinel)
    progressive_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap-jpeg",
            progressive_asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_two_jpeg_failure,
        ],
        [
            "wrap-jpeg",
            progressive_asset,
            "--stem",
            "fixed_point_asset",
            "--section",
            ".rodata",
            "--readonly",
            "-o",
            stage_three_jpeg_failure,
        ],
    )
    _expect_status(progressive_result, 1, "CupidObj progressive JPEG")
    if (
        progressive_result.stdout
        or "unsupported progressive JPEG frame; "
        "check in a baseline SOF0/SOF1 asset"
        not in progressive_result.stderr
        or stage_two_jpeg_failure.read_bytes() != sentinel
        or stage_three_jpeg_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidObj JPEG failure behavior differs")

    disk_boot = behavior_root / "disk-boot.bin"
    disk_kernel = behavior_root / "disk-kernel.bin"
    stage_two_template = behavior_root / "stage-three-disk-template.bin"
    stage_three_template = behavior_root / "stage-four-disk-template.bin"
    disk_boot.write_bytes(
        bytes((index * 37 + 11) & 0xFF for index in range(5 * 512))
    )
    disk_kernel.write_bytes(b"CUPID-OS")
    disk_arguments: list[str | Path] = [
        "disk-template",
        disk_boot,
        "--kernel",
        disk_kernel,
        "--image-sectors",
        "4208",
        "--fat-start-lba",
        "8",
    ]
    disk_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [*disk_arguments, "-o", stage_two_template],
        [*disk_arguments, "-o", stage_three_template],
    )
    _expect_status(disk_result, 0, "CupidObj disk template")
    stage_two_template_bytes = stage_two_template.read_bytes()
    if (
        disk_result.stdout
        or disk_result.stderr
        or stage_three_template.read_bytes() != stage_two_template_bytes
        or len(stage_two_template_bytes) != 38400
        or hashlib.sha256(stage_two_template_bytes).hexdigest()
        != "a1784fde1833c6cd24f49dff105ff8a70de5b9e619dd8883b4d92d597f241501"
    ):
        raise BootstrapError("CupidObj disk template differs")

    overlapping_kernel = behavior_root / "overlapping-kernel.bin"
    stage_two_template_failure = (
        behavior_root / "stage-three-disk-template-failure.bin"
    )
    stage_three_template_failure = (
        behavior_root / "stage-four-disk-template-failure.bin"
    )
    overlapping_kernel.write_bytes(b"K" * (3 * 512 + 1))
    stage_two_template_failure.write_bytes(sentinel)
    stage_three_template_failure.write_bytes(sentinel)
    overlapping_arguments: list[str | Path] = [
        "disk-template",
        disk_boot,
        "--kernel",
        overlapping_kernel,
        "--image-sectors",
        "4208",
        "--fat-start-lba",
        "8",
    ]
    overlap_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [*overlapping_arguments, "-o", stage_two_template_failure],
        [*overlapping_arguments, "-o", stage_three_template_failure],
    )
    _expect_status(overlap_result, 1, "CupidObj overlapping kernel")
    if (
        overlap_result.stdout
        or "overlaps FAT partition at LBA 8" not in overlap_result.stderr
        or stage_two_template_failure.read_bytes() != sentinel
        or stage_three_template_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidObj disk-template failure differs")

    iso_manifest = behavior_root / "iso-fixture.manifest"
    iso_alpha = behavior_root / "iso-alpha.bin"
    iso_empty = behavior_root / "iso-empty.bin"
    iso_long_name = behavior_root / "iso-long-name.bin"
    iso_nested = behavior_root / "iso-nested.bin"
    iso_value = behavior_root / "iso-value.bin"
    stage_two_iso = behavior_root / "stage-three-iso-fixture.iso"
    stage_three_iso = behavior_root / "stage-four-iso-fixture.iso"
    iso_manifest.write_text(
        "alpha.txt\n"
        "empty.bin\n"
        "long_named_file.txt\n"
        "sub\n"
        "sub/nested.txt\n"
        "sub/nested\n"
        "sub/nested/value.bin\n",
        encoding="ascii",
        newline="\n",
    )
    iso_alpha.write_bytes(b"Cupid ISO fixed point\n")
    iso_empty.write_bytes(b"")
    iso_long_name.write_bytes(b"long logical name\n")
    iso_nested.write_bytes(b"nested\n")
    iso_value.write_bytes(
        bytes((index * 29 + 7) & 0xFF for index in range(4096))
    )
    iso_arguments: list[str | Path] = [
        "iso-fixture",
        iso_manifest,
        "--file",
        "alpha.txt",
        iso_alpha,
        "--file",
        "empty.bin",
        iso_empty,
        "--file",
        "long_named_file.txt",
        iso_long_name,
        "--directory",
        "sub",
        "--file",
        "sub/nested.txt",
        iso_nested,
        "--directory",
        "sub/nested",
        "--file",
        "sub/nested/value.bin",
        iso_value,
    ]
    iso_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [*iso_arguments, "-o", stage_two_iso],
        [*iso_arguments, "-o", stage_three_iso],
    )
    _expect_status(iso_result, 0, "CupidObj ISO fixture")
    stage_two_iso_bytes = stage_two_iso.read_bytes()
    if (
        iso_result.stdout
        or iso_result.stderr
        or stage_three_iso.read_bytes() != stage_two_iso_bytes
        or len(stage_two_iso_bytes) != 59392
        or hashlib.sha256(stage_two_iso_bytes).hexdigest()
        != "1b733dd65ee099c2499802302f486d2716de8afda8bd2fa9f44ff0a7d0699dd4"
    ):
        raise BootstrapError("CupidObj ISO fixture differs")

    missing_parent_manifest = behavior_root / "missing-parent.manifest"
    missing_parent_source = behavior_root / "missing-parent.bin"
    stage_two_iso_failure = behavior_root / "stage-three-iso-failure.iso"
    stage_three_iso_failure = behavior_root / "stage-four-iso-failure.iso"
    missing_parent_manifest.write_text(
        "lost/payload.bin\n", encoding="ascii", newline="\n"
    )
    missing_parent_source.write_bytes(b"payload")
    stage_two_iso_failure.write_bytes(sentinel)
    stage_three_iso_failure.write_bytes(sentinel)
    missing_parent_arguments: list[str | Path] = [
        "iso-fixture",
        missing_parent_manifest,
        "--file",
        "lost/payload.bin",
        missing_parent_source,
    ]
    missing_parent_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [*missing_parent_arguments, "-o", stage_two_iso_failure],
        [*missing_parent_arguments, "-o", stage_three_iso_failure],
    )
    _expect_status(
        missing_parent_result, 1, "CupidObj missing ISO parent"
    )
    if (
        missing_parent_result.stdout
        or "directory parent" not in missing_parent_result.stderr
        or stage_two_iso_failure.read_bytes() != sentinel
        or stage_three_iso_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidObj ISO failure behavior differs")

    profile_snapshot = behavior_root / "profile-manifest.snapshot"
    stage_two_profile = behavior_root / "stage-three-profile-manifest.json"
    stage_three_profile = behavior_root / "stage-four-profile-manifest.json"
    profile_schema = "cupid.doom-profile-inputs.v1"
    profile_sizes = (129, 0, 65, 3, 64, 55, 63, 56)
    profile_inputs = tuple(
        (
            f"hash/length-{size:03d}.h",
            bytes(index % 251 for index in range(size)),
        )
        for size in profile_sizes
    )
    profile_headers = tuple(path for path, _contents in profile_inputs)
    profile_membership = (
        (
            "doom-tree",
            profile_headers,
            ("kernel/doom/z.cc", "kernel/doom/a.cc"),
        ),
        (
            "doom-compat",
            profile_headers[::2],
            ("kernel/doom/d.cc",),
        ),
    )
    profile_payload = _profile_snapshot_payload(
        profile_schema,
        profile_membership,
        profile_inputs,
    )
    profile_snapshot.write_bytes(profile_payload)
    profile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        ["profile-manifest", profile_snapshot, "-o", stage_two_profile],
        ["profile-manifest", profile_snapshot, "-o", stage_three_profile],
    )
    _expect_status(profile_result, 0, "CupidObj profile manifest")
    expected_profile = (
        json.dumps(
            {
                "schema": profile_schema,
                "profiles": {
                    name: sorted(headers)
                    for name, headers, _sources in profile_membership
                },
                "sources": {
                    name: sorted(sources)
                    for name, _headers, sources in profile_membership
                },
                "inputs": [
                    {
                        "path": path,
                        "bytes": len(contents),
                        "sha256": hashlib.sha256(contents).hexdigest(),
                    }
                    for path, contents in sorted(profile_inputs)
                ],
            },
            indent=2,
            sort_keys=True,
        )
        + "\n"
    ).encode("ascii")
    if (
        profile_result.stdout
        or profile_result.stderr
        or stage_two_profile.read_bytes() != expected_profile
        or stage_three_profile.read_bytes() != expected_profile
    ):
        raise BootstrapError("CupidObj profile manifest differs")

    profile_failure_cases = (
        ("truncated", profile_payload[:-1], "snapshot is truncated"),
        (
            "unsafe-path",
            _profile_snapshot_payload(
                profile_schema,
                (
                    (
                        "doom-tree",
                        ("../unsafe.h",),
                        ("kernel/doom/a.cc",),
                    ),
                ),
                (("../unsafe.h", b"unsafe"),),
            ),
            "repository path is invalid",
        ),
        (
            "case-collision",
            _profile_snapshot_payload(
                profile_schema,
                (
                    (
                        "doom-tree",
                        ("a.h", "A.h"),
                        ("kernel/doom/a.cc",),
                    ),
                ),
                (("a.h", b"a"),),
            ),
            "header path has a case collision",
        ),
    )
    for failure_name, failure_payload, failure_message in profile_failure_cases:
        failure_snapshot = behavior_root / f"{failure_name}-profile.snapshot"
        stage_two_profile_failure = (
            behavior_root
            / f"stage-three-{failure_name}-profile-manifest-failure.json"
        )
        stage_three_profile_failure = (
            behavior_root
            / f"stage-four-{failure_name}-profile-manifest-failure.json"
        )
        failure_snapshot.write_bytes(failure_payload)
        stage_two_profile_failure.write_bytes(sentinel)
        stage_three_profile_failure.write_bytes(sentinel)
        failure_result = _run_stage_pair(
            runner,
            stage_two,
            stage_three,
            "cupidobj",
            [
                "profile-manifest",
                failure_snapshot,
                "-o",
                stage_two_profile_failure,
            ],
            [
                "profile-manifest",
                failure_snapshot,
                "-o",
                stage_three_profile_failure,
            ],
        )
        _expect_status(
            failure_result,
            1,
            f"CupidObj {failure_name} profile manifest",
        )
        if (
            failure_result.stdout
            or failure_message not in failure_result.stderr
            or stage_two_profile_failure.read_bytes() != sentinel
            or stage_three_profile_failure.read_bytes() != sentinel
        ):
            raise BootstrapError(
                f"CupidObj {failure_name} profile failure differs"
            )

    link_source = behavior_root / "start.asm"
    stage_two_link_object = behavior_root / "stage-three-start.o"
    stage_three_link_object = behavior_root / "stage-four-start.o"
    link_source.write_text(
        "BITS 32\n"
        "global _start:function\n"
        "section .text\n"
        "_start:\n"
        "    mov eax, 1\n"
        "    xor ebx, ebx\n"
        "    int 0x80\n",
        encoding="utf-8",
        newline="\n",
    )
    link_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        ["-f", "elf32", link_source, "-o", stage_two_link_object],
        ["-f", "elf32", link_source, "-o", stage_three_link_object],
    )
    _expect_status(
        link_assembly_result, 0, "CupidASM relocatable assembly"
    )
    if (
        link_assembly_result.stdout
        or link_assembly_result.stderr
        or stage_two_link_object.read_bytes()
        != stage_three_link_object.read_bytes()
    ):
        raise BootstrapError("CupidASM relocatable output differs")
    _validate_i386_relocatable(stage_two_link_object)
    _certify_stage_pair_relocatable_code_anchors(
        runner,
        stage_two,
        stage_three,
        stage_two_link_object,
        stage_three_link_object,
        "CupidDis fixed-address startup code anchors",
    )

    stage_two_linked = behavior_root / "stage-three-linked.elf"
    stage_three_linked = behavior_root / "stage-four-linked.elf"
    link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "elf_i386",
            "--text-address",
            "0x00600000",
            "--entry",
            "_start",
            "-o",
            stage_two_linked,
            stage_two_link_object,
        ],
        [
            "-m",
            "elf_i386",
            "--text-address",
            "0x00600000",
            "--entry",
            "_start",
            "-o",
            stage_three_linked,
            stage_three_link_object,
        ],
    )
    _expect_status(link_result, 0, "CupidLD fixed-address link")
    if (
        link_result.stdout
        or link_result.stderr
        or stage_two_linked.read_bytes()
        != stage_three_linked.read_bytes()
    ):
        raise BootstrapError("CupidLD fixed-address output differs")
    _validate_static_i386_elf(stage_two_linked, 0x00600000)

    stage_two_pe32 = behavior_root / "stage-three-fixed.exe"
    stage_three_pe32 = behavior_root / "stage-four-fixed.exe"
    pe32_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "-o",
            stage_two_pe32,
            stage_two_link_object,
        ],
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "-o",
            stage_three_pe32,
            stage_three_link_object,
        ],
    )
    _expect_status(pe32_result, 0, "CupidLD PE32 fixed image")
    if (
        pe32_result.stdout
        or pe32_result.stderr
        or stage_two_pe32.read_bytes()
        != stage_three_pe32.read_bytes()
    ):
        raise BootstrapError("CupidLD PE32 fixed-image output differs")
    _validate_static_i386_pe32(
        stage_two_pe32,
        0x00401000,
    )

    windows_start = source_root / "toolchain/hosted/i386-windows/start.asm"
    windows_contract = (
        source_root / "toolchain/tests/hosted_i386_windows_contract.cc"
    )
    stage_two_windows_start = behavior_root / "stage-three-windows-start.o"
    stage_three_windows_start = behavior_root / "stage-four-windows-start.o"
    windows_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        ["-f", "elf32", windows_start, "-o", stage_two_windows_start],
        ["-f", "elf32", windows_start, "-o", stage_three_windows_start],
    )
    _expect_status(
        windows_assembly_result, 0, "CupidASM Windows startup"
    )
    if (
        windows_assembly_result.stdout
        or windows_assembly_result.stderr
        or stage_two_windows_start.read_bytes()
        != stage_three_windows_start.read_bytes()
    ):
        raise BootstrapError("CupidASM Windows startup output differs")
    _validate_i386_relocatable(stage_two_windows_start)
    _certify_stage_pair_relocatable_code_anchors(
        runner,
        stage_two,
        stage_three,
        stage_two_windows_start,
        stage_three_windows_start,
        "CupidDis Windows startup code anchors",
    )

    local_windows_contract = behavior_root / "windows-contract.cc"
    local_windows_contract.write_bytes(windows_contract.read_bytes())
    stage_two_windows_contract = behavior_root / "stage-three-windows-contract.o"
    stage_three_windows_contract = behavior_root / "stage-four-windows-contract.o"
    windows_compiler_arguments: list[str | Path] = [
        "--root",
        behavior_root,
        "--freestanding",
        "-c",
        "/windows-contract.cc",
    ]
    windows_compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            *windows_compiler_arguments,
            "-o",
            "/stage-three-windows-contract.o",
        ],
        [
            *windows_compiler_arguments,
            "-o",
            "/stage-four-windows-contract.o",
        ],
    )
    _expect_status(
        windows_compile_result, 0, "CupidC Windows runtime contract"
    )
    if (
        windows_compile_result.stdout
        or windows_compile_result.stderr
        or stage_two_windows_contract.read_bytes()
        != stage_three_windows_contract.read_bytes()
    ):
        raise BootstrapError("CupidC Windows runtime object differs")
    _validate_i386_relocatable(stage_two_windows_contract)

    windows_imports = (
        ("__imp_ExitProcess", "KERNEL32.dll", "ExitProcess"),
        ("__imp_GetStdHandle", "KERNEL32.dll", "GetStdHandle"),
        ("__imp_WriteFile", "KERNEL32.dll", "WriteFile"),
    )
    windows_import_selectors = tuple(
        f"{slot}={library}:{procedure}"
        for slot, library, procedure in windows_imports
    )
    stage_two_windows_image = behavior_root / "stage-three-windows.exe"
    stage_three_windows_image = behavior_root / "stage-four-windows.exe"
    windows_link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "--import",
            windows_import_selectors[2],
            "--import",
            windows_import_selectors[0],
            "--import",
            windows_import_selectors[1],
            "-o",
            stage_two_windows_image,
            stage_two_windows_start,
            stage_two_windows_contract,
        ],
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "--import",
            windows_import_selectors[1],
            "--import",
            windows_import_selectors[2],
            "--import",
            windows_import_selectors[0],
            "-o",
            stage_three_windows_image,
            stage_three_windows_start,
            stage_three_windows_contract,
        ],
    )
    _expect_status(
        windows_link_result, 0, "CupidLD imported Windows image"
    )
    if (
        windows_link_result.stdout
        or windows_link_result.stderr
        or stage_two_windows_image.read_bytes()
        != stage_three_windows_image.read_bytes()
    ):
        raise BootstrapError("Cupid-built Windows image differs")
    _validate_static_i386_pe32(
        stage_two_windows_image,
        0x00401000,
        (("KERNEL32.dll", ("ExitProcess", "GetStdHandle", "WriteFile")),),
    )
    windows_loader: dict[str, object] = {"status": "not-run"}
    if os.name == "nt":
        try:
            native_result = subprocess.run(
                [str(stage_two_windows_image)],
                cwd=source_root,
                capture_output=True,
                timeout=10,
            )
        except (OSError, subprocess.TimeoutExpired) as error:
            raise BootstrapError(
                f"Cupid-built Windows image could not run: {error}"
            ) from error
        if (
            native_result.returncode != 37
            or native_result.stdout != b"Cupid-built Windows runtime: ok\n"
            or native_result.stderr
        ):
            raise BootstrapError("Cupid-built Windows runtime differs")
        windows_loader = {
            "return_code": native_result.returncode,
            "status": "pass",
            "stderr": native_result.stderr.decode("ascii"),
            "stdout": native_result.stdout.decode("ascii"),
        }

    windows_tool_start = (
        source_root / "toolchain/hosted/i386-windows/tool_start.asm"
    )
    stage_two_windows_tool_runtime = (
        behavior_root / "stage-three-windows-tool-runtime.o"
    )
    stage_three_windows_tool_runtime = (
        behavior_root / "stage-four-windows-tool-runtime.o"
    )
    windows_tool_compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            "--root",
            source_root,
            "--gnu",
            "-c",
            "/toolchain/hosted/i386-windows/runtime.cc",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_two_windows_tool_runtime),
        ],
        [
            "--root",
            source_root,
            "--gnu",
            "-c",
            "/toolchain/hosted/i386-windows/runtime.cc",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_three_windows_tool_runtime),
        ],
        360,
    )
    _expect_status(
        windows_tool_compile_result, 0, "CupidC Windows tool runtime"
    )
    if (
        windows_tool_compile_result.stdout
        or windows_tool_compile_result.stderr
        or stage_two_windows_tool_runtime.read_bytes()
        != stage_three_windows_tool_runtime.read_bytes()
    ):
        raise BootstrapError("CupidC Windows tool runtime differs")
    _validate_i386_relocatable(stage_two_windows_tool_runtime)

    stage_two_windows_tool_start = (
        behavior_root / "stage-three-windows-tool-start.o"
    )
    stage_three_windows_tool_start = (
        behavior_root / "stage-four-windows-tool-start.o"
    )
    windows_tool_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        [
            "-f",
            "elf32",
            windows_tool_start,
            "-o",
            stage_two_windows_tool_start,
        ],
        [
            "-f",
            "elf32",
            windows_tool_start,
            "-o",
            stage_three_windows_tool_start,
        ],
        120,
    )
    _expect_status(
        windows_tool_assembly_result, 0, "CupidASM Windows tool startup"
    )
    if (
        windows_tool_assembly_result.stdout
        or windows_tool_assembly_result.stderr
        or stage_two_windows_tool_start.read_bytes()
        != stage_three_windows_tool_start.read_bytes()
    ):
        raise BootstrapError("CupidASM Windows tool startup differs")
    _validate_i386_relocatable(stage_two_windows_tool_start)
    _certify_stage_pair_relocatable_code_anchors(
        runner,
        stage_two,
        stage_three,
        stage_two_windows_tool_start,
        stage_three_windows_tool_start,
        "CupidDis Windows tool startup code anchors",
    )

    stage_two_windows_host_adapter = (
        behavior_root / "stage-three-windows-ctool-host.o"
    )
    stage_three_windows_host_adapter = (
        behavior_root / "stage-four-windows-ctool-host.o"
    )
    windows_host_adapter_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/ctool_host.cc",
            "-I",
            "/toolchain",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_two_windows_host_adapter),
        ],
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/ctool_host.cc",
            "-I",
            "/toolchain",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_three_windows_host_adapter),
        ],
        360,
    )
    _expect_status(
        windows_host_adapter_result, 0, "CupidC Windows host adapter"
    )
    if (
        windows_host_adapter_result.stdout
        or windows_host_adapter_result.stderr
        or stage_two_windows_host_adapter.read_bytes()
        != stage_three_windows_host_adapter.read_bytes()
    ):
        raise BootstrapError("CupidC Windows host adapter differs")
    _validate_i386_relocatable(stage_two_windows_host_adapter)

    stage_two_windows_publication_runtime = (
        behavior_root / "stage-three-windows-publication-runtime.o"
    )
    stage_three_windows_publication_runtime = (
        behavior_root / "stage-four-windows-publication-runtime.o"
    )
    windows_publication_compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/hosted/i386-windows/publication_runtime.cc",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(
                source_root, stage_two_windows_publication_runtime
            ),
        ],
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/hosted/i386-windows/publication_runtime.cc",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(
                source_root, stage_three_windows_publication_runtime
            ),
        ],
        360,
    )
    _expect_status(
        windows_publication_compile_result,
        0,
        "CupidC Windows publication runtime",
    )
    if (
        windows_publication_compile_result.stdout
        or windows_publication_compile_result.stderr
        or stage_two_windows_publication_runtime.read_bytes()
        != stage_three_windows_publication_runtime.read_bytes()
    ):
        raise BootstrapError("CupidC Windows publication runtime differs")
    _validate_i386_relocatable(stage_two_windows_publication_runtime)

    windows_publication_start = (
        source_root / "toolchain/hosted/i386-windows/publication_start.asm"
    )
    stage_two_windows_publication_start = (
        behavior_root / "stage-three-windows-publication-start.o"
    )
    stage_three_windows_publication_start = (
        behavior_root / "stage-four-windows-publication-start.o"
    )
    windows_publication_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        [
            "-f",
            "elf32",
            windows_publication_start,
            "-o",
            stage_two_windows_publication_start,
        ],
        [
            "-f",
            "elf32",
            windows_publication_start,
            "-o",
            stage_three_windows_publication_start,
        ],
        120,
    )
    _expect_status(
        windows_publication_assembly_result,
        0,
        "CupidASM Windows publication startup",
    )
    if (
        windows_publication_assembly_result.stdout
        or windows_publication_assembly_result.stderr
        or stage_two_windows_publication_start.read_bytes()
        != stage_three_windows_publication_start.read_bytes()
    ):
        raise BootstrapError("CupidASM Windows publication startup differs")
    _validate_i386_relocatable(stage_two_windows_publication_start)
    _certify_stage_pair_relocatable_code_anchors(
        runner,
        stage_two,
        stage_three,
        stage_two_windows_publication_start,
        stage_three_windows_publication_start,
        "CupidDis Windows publication startup code anchors",
    )

    windows_cupiddis_imports = (
        ("__imp_CloseHandle", "KERNEL32.dll", "CloseHandle"),
        ("__imp_CreateFileA", "KERNEL32.dll", "CreateFileA"),
        ("__imp_ExitProcess", "KERNEL32.dll", "ExitProcess"),
        ("__imp_GetCommandLineA", "KERNEL32.dll", "GetCommandLineA"),
        (
            "__imp_GetCurrentDirectoryA",
            "KERNEL32.dll",
            "GetCurrentDirectoryA",
        ),
        (
            "__imp_GetFileInformationByHandle",
            "KERNEL32.dll",
            "GetFileInformationByHandle",
        ),
        ("__imp_GetLastError", "KERNEL32.dll", "GetLastError"),
        ("__imp_GetStdHandle", "KERNEL32.dll", "GetStdHandle"),
        ("__imp_ReadFile", "KERNEL32.dll", "ReadFile"),
        ("__imp_SetFilePointer", "KERNEL32.dll", "SetFilePointer"),
        ("__imp_VirtualAlloc", "KERNEL32.dll", "VirtualAlloc"),
        ("__imp_VirtualFree", "KERNEL32.dll", "VirtualFree"),
        ("__imp_WriteFile", "KERNEL32.dll", "WriteFile"),
    )
    windows_cupidld_imports = tuple(
        sorted(
            windows_cupiddis_imports
            + (
                ("__imp_DeleteFileA", "KERNEL32.dll", "DeleteFileA"),
                (
                    "__imp_FlushFileBuffers",
                    "KERNEL32.dll",
                    "FlushFileBuffers",
                ),
                (
                    "__imp_GetFullPathNameA",
                    "KERNEL32.dll",
                    "GetFullPathNameA",
                ),
                ("__imp_MoveFileExA", "KERNEL32.dll", "MoveFileExA"),
            ),
            key=lambda item: item[2],
        )
    )
    windows_cupiddis_import_selectors = tuple(
        f"{slot}={library}:{procedure}"
        for slot, library, procedure in windows_cupiddis_imports
    )
    stage_two_windows_cupiddis_main = (
        behavior_root / "stage-three-windows-cupiddis-main.o"
    )
    stage_three_windows_cupiddis_main = (
        behavior_root / "stage-four-windows-cupiddis-main.o"
    )
    windows_cupiddis_main_compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/cupiddis_main.cc",
            "-I",
            "/toolchain",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_two_windows_cupiddis_main),
        ],
        [
            "--root",
            source_root,
            "-D",
            "_WIN32=1",
            "-c",
            "/toolchain/cupiddis_main.cc",
            "-I",
            "/toolchain",
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(source_root, stage_three_windows_cupiddis_main),
        ],
        360,
    )
    _expect_status(
        windows_cupiddis_main_compile_result,
        0,
        "CupidC Windows CupidDis driver",
    )
    if (
        windows_cupiddis_main_compile_result.stdout
        or windows_cupiddis_main_compile_result.stderr
        or stage_two_windows_cupiddis_main.read_bytes()
        != stage_three_windows_cupiddis_main.read_bytes()
    ):
        raise BootstrapError("CupidC Windows CupidDis driver differs")
    _validate_i386_relocatable(stage_two_windows_cupiddis_main)
    stage_two_windows_cupiddis_replacements = {
        "cupiddis_main": stage_two_windows_cupiddis_main,
        "ctool_host": stage_two_windows_host_adapter,
    }
    stage_three_windows_cupiddis_replacements = {
        "cupiddis_main": stage_three_windows_cupiddis_main,
        "ctool_host": stage_three_windows_host_adapter,
    }
    stage_two_windows_cupiddis_link_objects = [
        (
            stage_two_windows_cupiddis_replacements[name]
            if name in stage_two_windows_cupiddis_replacements
            else stage_two.objects[name]
        )
        for name in EXPECTED_LINKS["cupiddis"][1:-1]
    ]
    stage_three_windows_cupiddis_link_objects = [
        (
            stage_three_windows_cupiddis_replacements[name]
            if name in stage_three_windows_cupiddis_replacements
            else stage_three.objects[name]
        )
        for name in EXPECTED_LINKS["cupiddis"][1:-1]
    ]

    stage_two_windows_cupiddis = (
        behavior_root / "stage-three-cupiddis.exe"
    )
    stage_three_windows_cupiddis = (
        behavior_root / "stage-four-cupiddis.exe"
    )
    stage_two_windows_cupiddis_arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    for selector in reversed(windows_cupiddis_import_selectors):
        stage_two_windows_cupiddis_arguments.extend(
            ("--import", selector)
        )
    stage_two_windows_cupiddis_arguments.extend(
        (
            "-o",
            stage_two_windows_cupiddis,
            stage_two_windows_tool_start,
            *stage_two_windows_cupiddis_link_objects,
            stage_two_windows_tool_runtime,
        )
    )
    stage_three_windows_cupiddis_arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    for selector in windows_cupiddis_import_selectors:
        stage_three_windows_cupiddis_arguments.extend(
            ("--import", selector)
        )
    stage_three_windows_cupiddis_arguments.extend(
        (
            "-o",
            stage_three_windows_cupiddis,
            stage_three_windows_tool_start,
            *stage_three_windows_cupiddis_link_objects,
            stage_three_windows_tool_runtime,
        )
    )
    windows_cupiddis_link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        stage_two_windows_cupiddis_arguments,
        stage_three_windows_cupiddis_arguments,
        180,
    )
    _expect_status(
        windows_cupiddis_link_result, 0, "CupidLD Windows CupidDis"
    )
    if (
        windows_cupiddis_link_result.stdout
        or windows_cupiddis_link_result.stderr
        or stage_two_windows_cupiddis.read_bytes()
        != stage_three_windows_cupiddis.read_bytes()
    ):
        raise BootstrapError("Cupid-built Windows CupidDis differs")
    _validate_static_i386_pe32(
        stage_two_windows_cupiddis,
        0x00401000,
        (
            (
                "KERNEL32.dll",
                tuple(
                    procedure
                    for _slot, _library, procedure
                    in windows_cupiddis_imports
                ),
            ),
        ),
    )

    windows_runtime_contract_source = (
        "/toolchain/tests/hosted_i386_windows_runtime_contract.cc"
    )
    stage_two_windows_runtime_contract = (
        behavior_root / "stage-three-windows-runtime-contract.o"
    )
    stage_three_windows_runtime_contract = (
        behavior_root / "stage-four-windows-runtime-contract.o"
    )
    windows_runtime_contract_compile_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidc",
        [
            "--root",
            source_root,
            "-c",
            windows_runtime_contract_source,
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(
                source_root, stage_two_windows_runtime_contract
            ),
        ],
        [
            "--root",
            source_root,
            "-c",
            windows_runtime_contract_source,
            "--include-angle",
            "/toolchain/hosted/i386-linux/include",
            "-o",
            _logical_path(
                source_root, stage_three_windows_runtime_contract
            ),
        ],
        360,
    )
    _expect_status(
        windows_runtime_contract_compile_result,
        0,
        "CupidC Windows runtime contract",
    )
    if (
        windows_runtime_contract_compile_result.stdout
        or windows_runtime_contract_compile_result.stderr
        or stage_two_windows_runtime_contract.read_bytes()
        != stage_three_windows_runtime_contract.read_bytes()
    ):
        raise BootstrapError("CupidC Windows runtime contract differs")
    _validate_i386_relocatable(stage_two_windows_runtime_contract)

    stage_two_windows_runtime_contract_image = (
        behavior_root / "stage-three-windows-runtime-contract.exe"
    )
    stage_three_windows_runtime_contract_image = (
        behavior_root / "stage-four-windows-runtime-contract.exe"
    )
    stage_two_windows_runtime_contract_arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    for selector in windows_cupiddis_import_selectors:
        stage_two_windows_runtime_contract_arguments.extend(
            ("--import", selector)
        )
    stage_two_windows_runtime_contract_arguments.extend(
        (
            "-o",
            stage_two_windows_runtime_contract_image,
            stage_two_windows_tool_start,
            stage_two_windows_runtime_contract,
            stage_two_windows_tool_runtime,
        )
    )
    stage_three_windows_runtime_contract_arguments: list[str | Path] = [
        "-m",
        "i386pe",
        "--text-address",
        "0x00401000",
        "--entry",
        "_start",
    ]
    for selector in reversed(windows_cupiddis_import_selectors):
        stage_three_windows_runtime_contract_arguments.extend(
            ("--import", selector)
        )
    stage_three_windows_runtime_contract_arguments.extend(
        (
            "-o",
            stage_three_windows_runtime_contract_image,
            stage_three_windows_tool_start,
            stage_three_windows_runtime_contract,
            stage_three_windows_tool_runtime,
        )
    )
    windows_runtime_contract_link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        stage_two_windows_runtime_contract_arguments,
        stage_three_windows_runtime_contract_arguments,
        180,
    )
    _expect_status(
        windows_runtime_contract_link_result,
        0,
        "CupidLD Windows runtime contract",
    )
    if (
        windows_runtime_contract_link_result.stdout
        or windows_runtime_contract_link_result.stderr
        or stage_two_windows_runtime_contract_image.read_bytes()
        != stage_three_windows_runtime_contract_image.read_bytes()
    ):
        raise BootstrapError("Cupid-built Windows runtime contract differs")
    _validate_static_i386_pe32(
        stage_two_windows_runtime_contract_image,
        0x00401000,
        (
            (
                "KERNEL32.dll",
                tuple(
                    procedure
                    for _slot, _library, procedure
                    in windows_cupiddis_imports
                ),
            ),
        ),
    )

    windows_native_tool_plans = {
        "cupidasm": (
            "publication_start",
            "cupidasm_main",
            "cupidasm",
            "ctool_host",
            "ctool",
            "elf32",
            "x86",
            "publication_runtime",
        ),
        "cupidc": (
            "cupidc_main",
            "cupidc_emit",
            "cupidc_ir",
            "cupidc_frontend",
            "cupidc_type",
            "cupidc_pp",
            "ctool_host",
            "ctool",
            "elf32",
            "x86",
        ),
        "cupidld": (
            "publication_start",
            "cupidld_main",
            "cupidld",
            "ctool_host",
            "ctool",
            "elf32",
            "publication_runtime",
        ),
        "cupidobj": (
            "cupidobj_main",
            "cupidobj",
            "iso_fixture_bundle",
            "ctool_host",
            "ctool",
            "elf32",
        ),
    }
    windows_native_tool_imports = {
        "cupidasm": windows_cupidld_imports,
        "cupidc": windows_cupiddis_imports,
        "cupidld": windows_cupidld_imports,
        "cupidobj": windows_cupiddis_imports,
    }
    windows_native_stage_two_extras = {
        "cupidasm": {
            "publication_runtime": stage_two_windows_publication_runtime,
            "publication_start": stage_two_windows_publication_start,
        },
        "cupidld": {
            "publication_runtime": stage_two_windows_publication_runtime,
            "publication_start": stage_two_windows_publication_start,
        },
    }
    windows_native_stage_three_extras = {
        "cupidasm": {
            "publication_runtime": stage_three_windows_publication_runtime,
            "publication_start": stage_three_windows_publication_start,
        },
        "cupidld": {
            "publication_runtime": stage_three_windows_publication_runtime,
            "publication_start": stage_three_windows_publication_start,
        },
    }
    windows_native_tool_images: dict[str, Path] = {}
    windows_native_tool_artifacts: dict[str, dict[str, object]] = {}
    for tool_name, link_objects in windows_native_tool_plans.items():
        stage_two_native_tool, _stage_three_native_tool, artifacts = (
            _build_windows_tool_image(
                runner,
                source_root,
                behavior_root,
                stage_two,
                stage_three,
                tool_name,
                link_objects,
                windows_native_tool_imports[tool_name],
                stage_two_windows_tool_start,
                stage_three_windows_tool_start,
                stage_two_windows_tool_runtime,
                stage_three_windows_tool_runtime,
                stage_two_windows_host_adapter,
                stage_three_windows_host_adapter,
                windows_native_stage_two_extras.get(tool_name, {}),
                windows_native_stage_three_extras.get(tool_name, {}),
            )
        )
        windows_native_tool_images[tool_name] = stage_two_native_tool
        windows_native_tool_artifacts[tool_name] = artifacts

    windows_native_tool_loaders: dict[str, dict[str, object]] = {
        name: {"status": "not-run"} for name in windows_native_tool_plans
    }
    if os.name == "nt":
        windows_invalid_assembly = behavior_root / "windows-invalid.asm"
        windows_invalid_assembly.write_text(
            "BITS 16\nthis_is_not_an_instruction ax\n",
            encoding="ascii",
            newline="\n",
        )
        missing_native_input = behavior_root / "missing-native-input.bin"
        native_checks = {
            "cupidasm": (
                [
                    "-f",
                    "bin",
                    str(assembly_source),
                    "-o",
                    str(behavior_root / "native-cupidasm.bin"),
                ],
                [
                    "-f",
                    "bin",
                    str(windows_invalid_assembly),
                    "-o",
                    str(behavior_root / "native-cupidasm-failure.bin"),
                ],
                behavior_root / "native-cupidasm.bin",
                behavior_root / "native-cupidasm-failure.bin",
                stage_two_binary,
                "unknown Cupid ASM instruction mnemonic",
            ),
            "cupidc": (
                [
                    "-c",
                    str(valid_source),
                    "-o",
                    str(behavior_root / "native-cupidc.o"),
                ],
                [
                    "-c",
                    str(invalid_source),
                    "-o",
                    str(behavior_root / "native-cupidc-failure.o"),
                ],
                behavior_root / "native-cupidc.o",
                behavior_root / "native-cupidc-failure.o",
                stage_two_valid,
                "error CT",
            ),
            "cupidobj": (
                [
                    "wrap",
                    str(asset),
                    "--stem",
                    "fixed_point_asset",
                    "--section",
                    ".rodata",
                    "--readonly",
                    "-o",
                    str(behavior_root / "native-cupidobj.o"),
                ],
                [
                    "wrap",
                    str(missing_native_input),
                    "--stem",
                    "missing_native_input",
                    "-o",
                    str(behavior_root / "native-cupidobj-failure.o"),
                ],
                behavior_root / "native-cupidobj.o",
                behavior_root / "native-cupidobj-failure.o",
                stage_two_wrapped,
                "not_found",
            ),
        }
        for tool_name, (
            success_arguments,
            failure_arguments,
            native_output,
            failure_output,
            reference_output,
            failure_diagnostic,
        ) in native_checks.items():
            failure_output.write_bytes(sentinel)
            reference_help = runner.run(
                stage_two.tools[tool_name], ["--help"], 60
            )
            try:
                native_help = subprocess.run(
                    [str(windows_native_tool_images[tool_name]), "--help"],
                    cwd=behavior_root,
                    capture_output=True,
                    text=True,
                    timeout=20,
                )
                native_success = subprocess.run(
                    [
                        str(windows_native_tool_images[tool_name]),
                        *success_arguments,
                    ],
                    cwd=behavior_root,
                    capture_output=True,
                    text=True,
                    timeout=60,
                )
                native_failure = subprocess.run(
                    [
                        str(windows_native_tool_images[tool_name]),
                        *failure_arguments,
                    ],
                    cwd=behavior_root,
                    capture_output=True,
                    text=True,
                    timeout=60,
                )
            except (OSError, subprocess.TimeoutExpired) as error:
                raise BootstrapError(
                    f"Cupid-built Windows {tool_name} could not run: {error}"
                ) from error
            if (
                reference_help.returncode != 0
                or reference_help.stderr
                or native_help.returncode != 0
                or native_help.stdout != reference_help.stdout
                or native_help.stderr
                or native_success.returncode != 0
                or native_success.stdout
                or native_success.stderr
                or native_output.read_bytes() != reference_output.read_bytes()
                or native_failure.returncode != 1
                or native_failure.stdout
                or failure_diagnostic not in native_failure.stderr
                or failure_output.read_bytes() != sentinel
            ):
                raise BootstrapError(
                    f"Cupid-built Windows {tool_name} behavior differs"
                )
            windows_native_tool_loaders[tool_name] = {
                "failure_return_code": native_failure.returncode,
                "help_return_code": native_help.returncode,
                "output_sha256": _sha256(native_output),
                "output_size": native_output.stat().st_size,
                "return_code": native_success.returncode,
                "status": "pass",
            }

        native_cupidld_output = behavior_root / "native linked output.exe"
        native_cupidld_output.write_bytes(sentinel)
        occupied_cupidld_candidate = behavior_root / (
            "native linked output.exe.cupid-tmp-00000000"
        )
        occupied_cupidld_candidate.write_bytes(b"occupied")
        native_cupidld_arguments: list[str] = [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            *(
                value
                for selector in windows_cupiddis_import_selectors
                for value in ("--import", selector)
            ),
        ]
        native_cupidld_arguments.extend(
            (
                "-o",
                native_cupidld_output.name,
                stage_two_windows_tool_start.name,
                stage_two_windows_runtime_contract.name,
                stage_two_windows_tool_runtime.name,
            )
        )
        blocked_cupidld_output = behavior_root / "blocked-output.exe"
        blocked_cupidld_output.mkdir()
        blocked_cupidld_arguments = list(native_cupidld_arguments)
        blocked_cupidld_arguments[
            blocked_cupidld_arguments.index(native_cupidld_output.name)
        ] = blocked_cupidld_output.name
        reference_cupidld_help = runner.run(
            stage_two.tools["cupidld"], ["--help"], 60
        )
        try:
            native_cupidld_help = subprocess.run(
                [str(windows_native_tool_images["cupidld"]), "--help"],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            native_cupidld_success = subprocess.run(
                [
                    str(windows_native_tool_images["cupidld"]),
                    *native_cupidld_arguments,
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=60,
            )
            native_cupidld_failure = subprocess.run(
                [
                    str(windows_native_tool_images["cupidld"]),
                    *blocked_cupidld_arguments,
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=60,
            )
        except (OSError, subprocess.TimeoutExpired) as error:
            raise BootstrapError(
                f"Cupid-built Windows CupidLD could not run: {error}"
            ) from error
        remaining_cupidld_candidates = sorted(
            behavior_root.glob("native linked output.exe.cupid-tmp-*")
        )
        remaining_blocked_candidates = sorted(
            behavior_root.glob("blocked-output.exe.cupid-tmp-*")
        )
        if (
            reference_cupidld_help.returncode != 0
            or reference_cupidld_help.stderr
            or native_cupidld_help.returncode != 0
            or native_cupidld_help.stdout != reference_cupidld_help.stdout
            or native_cupidld_help.stderr
            or native_cupidld_success.returncode != 0
            or native_cupidld_success.stdout
            or native_cupidld_success.stderr
            or native_cupidld_output.read_bytes()
            != stage_two_windows_runtime_contract_image.read_bytes()
            or occupied_cupidld_candidate.read_bytes() != b"occupied"
            or remaining_cupidld_candidates != [occupied_cupidld_candidate]
            or native_cupidld_failure.returncode != 1
            or native_cupidld_failure.stdout
            or "cupidld: link failed (io)" not in native_cupidld_failure.stderr
            or not blocked_cupidld_output.is_dir()
            or remaining_blocked_candidates
        ):
            raise BootstrapError(
                "Cupid-built Windows CupidLD publication behavior differs"
            )
        windows_native_tool_loaders["cupidld"] = {
            "failure_candidate_count": len(remaining_blocked_candidates),
            "failure_return_code": native_cupidld_failure.returncode,
            "help_return_code": native_cupidld_help.returncode,
            "occupied_candidate_sha256": _sha256(
                occupied_cupidld_candidate
            ),
            "output_sha256": _sha256(native_cupidld_output),
            "output_size": native_cupidld_output.stat().st_size,
            "return_code": native_cupidld_success.returncode,
            "status": "pass",
        }

    windows_cupiddis_loader: dict[str, object] = {"status": "not-run"}
    if os.name == "nt":
        windows_cupiddis_input = behavior_root / "quoted input.bin"
        windows_cupiddis_input.write_bytes(bytes([0x90, 0xC3]))
        raw_arguments: list[str | Path] = [
            "--raw",
            "--mode",
            "32",
            "--base",
            "0",
            windows_cupiddis_input,
        ]
        try:
            reference_disassembly = runner.run(
                stage_two.tools["cupiddis"], raw_arguments, 60
            )
            native_help = subprocess.run(
                [str(stage_two_windows_cupiddis), "--help"],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            native_disassembly = subprocess.run(
                [
                    str(stage_two_windows_cupiddis),
                    *[str(argument) for argument in raw_arguments],
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            valid_target_input = behavior_root / "valid target.bin"
            valid_target_input.write_bytes(bytes([0xEB, 0x00, 0xC3]))
            valid_target_arguments: list[str | Path] = [
                "--require-known",
                "--require-local-targets",
                "--raw",
                "--mode",
                "32",
                "--base",
                "0",
                valid_target_input,
            ]
            reference_valid_target = runner.run(
                stage_two.tools["cupiddis"], valid_target_arguments, 60
            )
            native_valid_target = subprocess.run(
                [
                    str(stage_two_windows_cupiddis),
                    *[str(argument) for argument in valid_target_arguments],
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            invalid_target_input = behavior_root / "invalid target.bin"
            invalid_target_input.write_bytes(bytes([0xEB, 0x7F]))
            invalid_target_arguments: list[str | Path] = [
                "--require-known",
                "--require-local-targets",
                "--raw",
                "--mode",
                "32",
                "--base",
                "0",
                invalid_target_input,
            ]
            reference_invalid_target = runner.run(
                stage_two.tools["cupiddis"], invalid_target_arguments, 60
            )
            native_invalid_target = subprocess.run(
                [
                    str(stage_two_windows_cupiddis),
                    *[str(argument) for argument in invalid_target_arguments],
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            missing_windows_input = behavior_root / "missing quoted input.bin"
            native_missing = subprocess.run(
                [
                    str(stage_two_windows_cupiddis),
                    "--raw",
                    "--mode",
                    "32",
                    "--base",
                    "0",
                    str(missing_windows_input),
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
        except (OSError, subprocess.TimeoutExpired) as error:
            raise BootstrapError(
                f"Cupid-built Windows CupidDis could not run: {error}"
            ) from error
        if (
            reference_disassembly.returncode != 0
            or reference_disassembly.stderr
            or native_help.returncode != 0
            or "usage: cupiddis" not in native_help.stdout
            or native_help.stderr
            or native_disassembly.returncode != 0
            or native_disassembly.stdout != reference_disassembly.stdout
            or native_disassembly.stderr
            or reference_valid_target.returncode != 0
            or reference_valid_target.stdout
            or reference_valid_target.stderr
            or native_valid_target.returncode != 0
            or native_valid_target.stdout
            or native_valid_target.stderr
            or reference_invalid_target.returncode != 1
            or reference_invalid_target.stdout
            or "1 of 1 direct relative targets invalid"
            not in reference_invalid_target.stderr
            or "1 outside image" not in reference_invalid_target.stderr
            or native_invalid_target.returncode != 1
            or native_invalid_target.stdout
            or "1 of 1 direct relative targets invalid"
            not in native_invalid_target.stderr
            or "1 outside image" not in native_invalid_target.stderr
            or native_missing.returncode != 1
            or native_missing.stdout
            or "cannot load" not in native_missing.stderr
            or "not_found" not in native_missing.stderr
        ):
            raise BootstrapError("Cupid-built Windows CupidDis behavior differs")
        windows_cupiddis_loader = {
            "help_return_code": native_help.returncode,
            "invalid_target_return_code": native_invalid_target.returncode,
            "local_target_return_code": native_valid_target.returncode,
            "missing_return_code": native_missing.returncode,
            "raw_return_code": native_disassembly.returncode,
            "raw_stdout_sha256": hashlib.sha256(
                native_disassembly.stdout.encode("utf-8")
            ).hexdigest(),
            "raw_stdout_size": len(
                native_disassembly.stdout.encode("utf-8")
            ),
            "status": "pass",
        }

    windows_runtime_contract_loader: dict[str, object] = {
        "status": "not-run"
    }
    if os.name == "nt":
        contract_output = behavior_root / "runtime contract output.bin"
        contract_missing = behavior_root / "runtime missing input.bin"
        contract_arguments = [
            "plain",
            "space arg",
            'quote"arg',
            "trailing\\",
            str(contract_output),
            str(contract_missing),
        ]
        try:
            native_contract = subprocess.run(
                [
                    str(stage_two_windows_runtime_contract_image),
                    *contract_arguments,
                ],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
            native_contract_failure = subprocess.run(
                [str(stage_two_windows_runtime_contract_image), "wrong"],
                cwd=behavior_root,
                capture_output=True,
                text=True,
                timeout=20,
            )
        except (OSError, subprocess.TimeoutExpired) as error:
            raise BootstrapError(
                "Cupid-built Windows runtime contract could not run: "
                f"{error}"
            ) from error
        if (
            native_contract.returncode != 0
            or native_contract.stdout
            != "Cupid-built Windows tool runtime: ok\n"
            or native_contract.stderr
            or not contract_output.is_file()
            or contract_output.read_bytes() != b"headtail"
            or native_contract_failure.returncode != 41
            or native_contract_failure.stdout
            or "windows runtime arguments: bad"
            not in native_contract_failure.stderr
        ):
            raise BootstrapError(
                "Cupid-built Windows runtime contract behavior differs"
            )
        windows_runtime_contract_loader = {
            "failure_return_code": native_contract_failure.returncode,
            "output_sha256": _sha256(contract_output),
            "output_size": contract_output.stat().st_size,
            "return_code": native_contract.returncode,
            "status": "pass",
            "stderr": native_contract.stderr,
            "stdout": native_contract.stdout,
        }

    invalid_import_source = behavior_root / "invalid-import.asm"
    invalid_import_source.write_text(
        "BITS 32\n"
        "extern __imp_ExitProcess\n"
        "global _start\n"
        "section .text\n"
        "_start:\n"
        "    call __imp_ExitProcess\n"
        "    ret\n",
        encoding="utf-8",
        newline="\n",
    )
    stage_two_invalid_import_object = (
        behavior_root / "stage-three-invalid-import.o"
    )
    stage_three_invalid_import_object = (
        behavior_root / "stage-four-invalid-import.o"
    )
    invalid_import_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        [
            "-f",
            "elf32",
            invalid_import_source,
            "-o",
            stage_two_invalid_import_object,
        ],
        [
            "-f",
            "elf32",
            invalid_import_source,
            "-o",
            stage_three_invalid_import_object,
        ],
    )
    _expect_status(
        invalid_import_assembly_result, 0, "CupidASM invalid import fixture"
    )
    if (
        invalid_import_assembly_result.stdout
        or invalid_import_assembly_result.stderr
        or stage_two_invalid_import_object.read_bytes()
        != stage_three_invalid_import_object.read_bytes()
    ):
        raise BootstrapError("CupidASM invalid import fixture differs")
    invalid_import_object = behavior_root / "invalid-import.o"
    invalid_import_object.write_bytes(
        stage_two_invalid_import_object.read_bytes()
    )
    stage_two_invalid_import_image = (
        behavior_root / "stage-three-invalid-import.exe"
    )
    stage_three_invalid_import_image = (
        behavior_root / "stage-four-invalid-import.exe"
    )
    stage_two_invalid_import_image.write_bytes(sentinel)
    stage_three_invalid_import_image.write_bytes(sentinel)
    invalid_import_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "--import",
            windows_import_selectors[0],
            "-o",
            stage_two_invalid_import_image,
            invalid_import_object,
        ],
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00401000",
            "--entry",
            "_start",
            "--import",
            windows_import_selectors[0],
            "-o",
            stage_three_invalid_import_image,
            invalid_import_object,
        ],
    )
    _expect_status(
        invalid_import_result, 1, "CupidLD direct IAT call"
    )
    if (
        invalid_import_result.stdout
        or "IAT symbols require an absolute zero-addend relocation"
        not in invalid_import_result.stderr
        or stage_two_invalid_import_image.read_bytes() != sentinel
        or stage_three_invalid_import_image.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidLD import failure behavior differs")

    symbol_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--nm", stage_two_linked],
        ["--nm", stage_three_linked],
    )
    _expect_status(symbol_result, 0, "CupidDis symbol listing")
    if " T _start\n" not in symbol_result.stdout or symbol_result.stderr:
        raise BootstrapError("CupidDis symbol listing differs")

    if evidence_out is not None:
        evidence_out["windows_runtime"] = {
            "artifacts": _artifact_inventory(
                {
                    "stage-four-contract": stage_three_windows_contract,
                    "stage-four-image": stage_three_windows_image,
                    "stage-four-start": stage_three_windows_start,
                    "stage-three-contract": stage_two_windows_contract,
                    "stage-three-image": stage_two_windows_image,
                    "stage-three-start": stage_two_windows_start,
                }
            ),
            "imports": [
                {
                    "library": library,
                    "procedure": procedure,
                    "slot": slot,
                }
                for slot, library, procedure in windows_imports
            ],
            "loader": windows_loader,
            "cupiddis": {
                "artifacts": _artifact_inventory(
                    {
                        "stage-four-image": stage_three_windows_cupiddis,
                        "stage-four-host-adapter": (
                            stage_three_windows_host_adapter
                        ),
                        "stage-four-main": (
                            stage_three_windows_cupiddis_main
                        ),
                        "stage-four-runtime": stage_three_windows_tool_runtime,
                        "stage-four-start": stage_three_windows_tool_start,
                        "stage-three-image": stage_two_windows_cupiddis,
                        "stage-three-host-adapter": (
                            stage_two_windows_host_adapter
                        ),
                        "stage-three-main": stage_two_windows_cupiddis_main,
                        "stage-three-runtime": stage_two_windows_tool_runtime,
                        "stage-three-start": stage_two_windows_tool_start,
                    }
                ),
                "imports": [
                    {
                        "library": library,
                        "procedure": procedure,
                        "slot": slot,
                    }
                    for slot, library, procedure in windows_cupiddis_imports
                ],
                "loader": windows_cupiddis_loader,
            },
            "runtime_contract": {
                "artifacts": _artifact_inventory(
                    {
                        "stage-four-contract": (
                            stage_three_windows_runtime_contract
                        ),
                        "stage-four-image": (
                            stage_three_windows_runtime_contract_image
                        ),
                        "stage-three-contract": (
                            stage_two_windows_runtime_contract
                        ),
                        "stage-three-image": (
                            stage_two_windows_runtime_contract_image
                        ),
                    }
                ),
                "loader": windows_runtime_contract_loader,
            },
            "native_tools": {
                tool_name: {
                    "artifacts": windows_native_tool_artifacts[tool_name],
                    "imports": [
                        {
                            "library": library,
                            "procedure": procedure,
                            "slot": slot,
                        }
                        for slot, library, procedure
                        in windows_native_tool_imports[tool_name]
                    ],
                    "loader": windows_native_tool_loaders[tool_name],
                }
                for tool_name in sorted(windows_native_tool_plans)
            },
        }

    ksyms_symbols = behavior_root / "kernel.symbols"
    stage_two_ksyms = behavior_root / "stage-three-ksyms.cc"
    stage_three_ksyms = behavior_root / "stage-four-ksyms.cc"
    ksyms_symbols.write_text(
        "00002000 T second\n"
        "00001000 T first\n"
        "00001000 T duplicate\n"
        "         U unresolved\n"
        "00003000 D data_only\n",
        encoding="ascii",
        newline="\n",
    )
    expected_ksyms = (
        "/* Auto-generated by tools/hostbuild.py -- do not edit. */\n"
        '#include "ksyms.h"\n\n'
        "/* i386 words preserve the blob bytes with fewer initializers. */\n"
        "const unsigned int\n"
        '__attribute__((section(".ksyms"), used, aligned(4)))\n'
        "ksym_blob[] = {\n"
        "  0x4d59534bu, 0x00000002u, 0x00000020u, 0x0000002du, "
        "0x00001000u, 0x00000000u, 0x00002000u, 0x00000006u,\n"
        "  0x73726966u, 0x65730074u, 0x646e6f63u, 0x00000000u,\n"
        "};\n\n"
        "const unsigned int ksym_blob_size = 45u;\n"
    ).encode("ascii")
    ksyms_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        ["ksyms-source", ksyms_symbols, "-o", stage_two_ksyms],
        ["ksyms-source", ksyms_symbols, "-o", stage_three_ksyms],
    )
    _expect_status(ksyms_result, 0, "CupidObj kernel symbol source")
    if (
        ksyms_result.stdout
        or ksyms_result.stderr
        or stage_two_ksyms.read_bytes() != expected_ksyms
        or stage_three_ksyms.read_bytes() != expected_ksyms
    ):
        raise BootstrapError("CupidObj kernel symbol source differs")

    stage_two_script = behavior_root / "stage-three-script.elf"
    stage_three_script = behavior_root / "stage-four-script.elf"
    script_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "elf_i386",
            "-T",
            source_root / "link.ld",
            "-o",
            stage_two_script,
            stage_two_link_object,
        ],
        [
            "-m",
            "elf_i386",
            "-T",
            source_root / "link.ld",
            "-o",
            stage_three_script,
            stage_three_link_object,
        ],
    )
    _expect_status(script_result, 0, "CupidLD script link")
    if (
        script_result.stdout
        or script_result.stderr
        or stage_two_script.read_bytes() != stage_three_script.read_bytes()
    ):
        raise BootstrapError("CupidLD script output differs")
    _validate_static_i386_elf(stage_two_script, 0x00100000)

    text_asset = behavior_root / "text.txt"
    stage_two_text = behavior_root / "stage-three-text.o"
    stage_three_text = behavior_root / "stage-four-text.o"
    text_asset.write_bytes(b"first\r\nsecond\r\n")
    text_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap-text",
            text_asset,
            "--identity",
            "fixed-point.txt",
            "-o",
            stage_two_text,
        ],
        [
            "wrap-text",
            text_asset,
            "--identity",
            "fixed-point.txt",
            "-o",
            stage_three_text,
        ],
    )
    _expect_status(text_result, 0, "CupidObj text wrap")
    if (
        text_result.stdout
        or text_result.stderr
        or stage_two_text.read_bytes() != stage_three_text.read_bytes()
    ):
        raise BootstrapError("CupidObj text wrap differs")
    _validate_i386_relocatable(stage_two_text)

    stage_two_flat = behavior_root / "stage-three-flat.bin"
    stage_three_flat = behavior_root / "stage-four-flat.bin"
    flat_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        ["flat", stage_two_linked, "-o", stage_two_flat],
        ["flat", stage_three_linked, "-o", stage_three_flat],
    )
    _expect_status(flat_result, 0, "CupidObj executable flatten")
    if (
        flat_result.stdout
        or flat_result.stderr
        or not stage_two_flat.read_bytes()
        or stage_two_flat.read_bytes() != stage_three_flat.read_bytes()
    ):
        raise BootstrapError("CupidObj flat output differs")

    invalid_ksyms = behavior_root / "invalid.symbols"
    stage_two_invalid_ksyms = behavior_root / "stage-three-invalid-ksyms.cc"
    stage_three_invalid_ksyms = behavior_root / "stage-four-invalid-ksyms.cc"
    invalid_ksyms.write_text(
        "100000000 T too_wide\n", encoding="ascii", newline="\n"
    )
    stage_two_invalid_ksyms.write_bytes(sentinel)
    stage_three_invalid_ksyms.write_bytes(sentinel)
    invalid_ksyms_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        ["ksyms-source", invalid_ksyms, "-o", stage_two_invalid_ksyms],
        ["ksyms-source", invalid_ksyms, "-o", stage_three_invalid_ksyms],
    )
    _expect_status(
        invalid_ksyms_result, 1, "CupidObj invalid kernel symbols"
    )
    if (
        invalid_ksyms_result.stdout
        or "address is outside i386" not in invalid_ksyms_result.stderr
        or stage_two_invalid_ksyms.read_bytes() != sentinel
        or stage_three_invalid_ksyms.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidObj kernel symbol failure differs")

    invalid_assembly = behavior_root / "invalid.asm"
    invalid_assembly.write_text(
        "BITS 16\nthis_is_not_an_instruction ax\n",
        encoding="utf-8",
        newline="\n",
    )
    stage_two_invalid_assembly = behavior_root / "stage-three-invalid.bin"
    stage_three_invalid_assembly = behavior_root / "stage-four-invalid.bin"
    stage_two_invalid_assembly.write_bytes(sentinel)
    stage_three_invalid_assembly.write_bytes(sentinel)
    invalid_assembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidasm",
        [
            "-f",
            "bin",
            invalid_assembly,
            "-o",
            stage_two_invalid_assembly,
        ],
        [
            "-f",
            "bin",
            invalid_assembly,
            "-o",
            stage_three_invalid_assembly,
        ],
    )
    _expect_status(
        invalid_assembly_result, 1, "CupidASM invalid source"
    )
    if (
        invalid_assembly_result.stdout
        or "unknown Cupid ASM instruction mnemonic"
        not in invalid_assembly_result.stderr
        or stage_two_invalid_assembly.read_bytes() != sentinel
        or stage_three_invalid_assembly.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidASM failure behavior differs")

    missing_input = behavior_root / "missing.bin"
    missing_disassembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--raw", "--mode", "16", "--base", "0", missing_input],
    )
    _expect_status(
        missing_disassembly_result, 1, "CupidDis missing input"
    )
    if (
        missing_disassembly_result.stdout
        or "cupiddis: cannot load "
        not in missing_disassembly_result.stderr
        or "(not_found)" not in missing_disassembly_result.stderr
    ):
        raise BootstrapError("CupidDis missing-input behavior differs")

    malformed_object = behavior_root / "malformed.o"
    malformed_object.write_bytes(b"\x7fELF")
    malformed_disassembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--all", malformed_object],
    )
    _expect_status(
        malformed_disassembly_result, 1, "CupidDis malformed input"
    )
    if (
        "ELF32 header is truncated"
        not in malformed_disassembly_result.stderr
    ):
        raise BootstrapError("CupidDis malformed-input behavior differs")

    strict_disassembly_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--require-known", stage_two_valid],
        ["--require-known", stage_three_valid],
    )
    _expect_status(
        strict_disassembly_result, 0, "CupidDis strict clean input"
    )
    if strict_disassembly_result.stdout or strict_disassembly_result.stderr:
        raise BootstrapError("CupidDis strict clean behavior differs")

    unowned_relocation = behavior_root / "unowned-relocation.o"
    unowned_relocation.write_bytes(_unowned_relocation_object_payload())
    relocation_ownership_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        ["--require-known", unowned_relocation],
        ["--require-known", unowned_relocation],
    )
    _expect_status(
        relocation_ownership_result,
        1,
        "CupidDis relocation ownership",
    )
    if (
        relocation_ownership_result.stdout
        or "1 of 1 executable relocations unmatched"
        not in relocation_ownership_result.stderr
    ):
        raise BootstrapError("CupidDis relocation ownership differs")

    _check_relocatable_local_target_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "",
    )
    _check_executable_local_target_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "",
    )
    _check_executable_code_anchor_behavior(
        runner,
        stage_two,
        stage_three,
        behavior_root,
        "",
    )

    truncated_code = behavior_root / "truncated-code.bin"
    truncated_code.write_bytes(bytes([0x0F]))
    strict_failure_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupiddis",
        [
            "--require-known",
            "--raw",
            "--mode=32",
            "--base=0",
            truncated_code,
        ],
    )
    _expect_status(
        strict_failure_result, 1, "CupidDis strict truncated input"
    )
    if (
        strict_failure_result.stdout
        or "truncated-code.bin: code check failed: "
        "0 known, 0 unknown, 0 invalid, 1 truncated"
        not in strict_failure_result.stderr
    ):
        raise BootstrapError("CupidDis strict failure behavior differs")

    stage_two_pe32_failure = behavior_root / "stage-three-invalid-pe32.exe"
    stage_three_pe32_failure = behavior_root / "stage-four-invalid-pe32.exe"
    stage_two_pe32_failure.write_bytes(sentinel)
    stage_three_pe32_failure.write_bytes(sentinel)
    invalid_pe32_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00402000",
            "--entry",
            "_start",
            "-o",
            stage_two_pe32_failure,
            stage_two_link_object,
        ],
        [
            "-m",
            "i386pe",
            "--text-address",
            "0x00402000",
            "--entry",
            "_start",
            "-o",
            stage_three_pe32_failure,
            stage_three_link_object,
        ],
    )
    _expect_status(
        invalid_pe32_result, 1, "CupidLD invalid PE32 text address"
    )
    if (
        invalid_pe32_result.stdout
        or "CupidLD PE32 requires text address 0x00401000"
        not in invalid_pe32_result.stderr
        or stage_two_pe32_failure.read_bytes() != sentinel
        or stage_three_pe32_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidLD PE32 failure behavior differs")

    stage_two_link_failure = behavior_root / "stage-three-link-failure.elf"
    stage_three_link_failure = behavior_root / "stage-four-link-failure.elf"
    stage_two_link_failure.write_bytes(sentinel)
    stage_three_link_failure.write_bytes(sentinel)
    malformed_link_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidld",
        [
            "-m",
            "elf_i386",
            "--text-address",
            "0x00600000",
            "--entry",
            "_start",
            "-o",
            stage_two_link_failure,
            malformed_object,
        ],
        [
            "-m",
            "elf_i386",
            "--text-address",
            "0x00600000",
            "--entry",
            "_start",
            "-o",
            stage_three_link_failure,
            malformed_object,
        ],
    )
    _expect_status(malformed_link_result, 1, "CupidLD malformed input")
    if (
        "ELF32 header is truncated" not in malformed_link_result.stderr
        or stage_two_link_failure.read_bytes() != sentinel
        or stage_three_link_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidLD malformed-input behavior differs")

    stage_two_obj_failure = behavior_root / "stage-three-obj-failure.o"
    stage_three_obj_failure = behavior_root / "stage-four-obj-failure.o"
    stage_two_obj_failure.write_bytes(sentinel)
    stage_three_obj_failure.write_bytes(sentinel)
    missing_obj_result = _run_stage_pair(
        runner,
        stage_two,
        stage_three,
        "cupidobj",
        [
            "wrap",
            missing_input,
            "--stem",
            "missing",
            "-o",
            stage_two_obj_failure,
        ],
        [
            "wrap",
            missing_input,
            "--stem",
            "missing",
            "-o",
            stage_three_obj_failure,
        ],
    )
    _expect_status(missing_obj_result, 1, "CupidObj missing input")
    if (
        missing_obj_result.stdout
        or "cupidobj: cannot load " not in missing_obj_result.stderr
        or "(not_found)" not in missing_obj_result.stderr
        or stage_two_obj_failure.read_bytes() != sentinel
        or stage_three_obj_failure.read_bytes() != sentinel
    ):
        raise BootstrapError("CupidObj missing-input behavior differs")

    return {
        "failure_cases": 66,
        "help_cases": len(tool_names) + 1,
        "success_cases": 73,
    }


def _artifact_inventory(paths: dict[str, Path]) -> dict[str, object]:
    return {
        name: {
            "sha256": _sha256(path),
            "size": path.stat().st_size,
        }
        for name, path in sorted(paths.items())
    }


def _require_bootstrap_output_available(output_root: Path) -> None:
    if output_root.is_symlink():
        raise BootstrapError("bootstrap output may not be a symlink")
    if not output_root.exists():
        return
    if not output_root.is_dir():
        raise BootstrapError("bootstrap output path is not a directory")
    occupied = sorted(path.name for path in output_root.iterdir())
    if occupied:
        visible = ", ".join(occupied[:3])
        if len(occupied) > 3:
            visible += f", and {len(occupied) - 3} more"
        raise BootstrapError(
            f"bootstrap output directory is not empty: {visible}"
        )


def _require_complete_publication(publication_root: Path) -> None:
    if publication_root.is_symlink() or not publication_root.is_dir():
        raise BootstrapError("bootstrap publication is not a directory")
    missing = [
        name
        for name in BOOTSTRAP_PUBLICATION_NAMES
        if not (publication_root / name).exists()
    ]
    if missing:
        raise BootstrapError(
            "bootstrap publication is incomplete: " + ", ".join(missing)
        )
    for name in ("stage-two", "stage-three", "stage-four", "behavior"):
        path = publication_root / name
        if path.is_symlink() or not path.is_dir():
            raise BootstrapError(
                f"bootstrap publication directory is invalid: {name}"
            )
    report_path = publication_root / "bootstrap-report.json"
    if report_path.is_symlink() or not report_path.is_file():
        raise BootstrapError("bootstrap publication report is invalid")
    unexpected = sorted(
        path.name
        for path in publication_root.iterdir()
        if path.name not in BOOTSTRAP_PUBLICATION_NAMES
    )
    if unexpected:
        raise BootstrapError(
            "bootstrap publication contains unexpected entries: "
            + ", ".join(unexpected)
        )


def publish_bootstrap_outputs(
    publication_root: Path,
    output_root: Path,
) -> None:
    """Publish one complete fixed-point evidence bundle."""
    _require_complete_publication(publication_root)
    output_root.parent.mkdir(parents=True, exist_ok=True)
    _require_bootstrap_output_available(output_root)
    restore_empty_output = output_root.exists()
    if restore_empty_output:
        try:
            output_root.rmdir()
        except OSError as error:
            raise BootstrapError(
                f"cannot prepare bootstrap output publication: {error}"
            ) from error
    try:
        publication_root.replace(output_root)
    except OSError as error:
        if restore_empty_output and not output_root.exists():
            try:
                output_root.mkdir()
            except OSError as restore_error:
                raise BootstrapError(
                    "cannot publish bootstrap output and cannot restore "
                    f"its empty directory: {restore_error}"
                ) from error
        raise BootstrapError(
            f"cannot publish bootstrap output: {error}"
        ) from error


def _bootstrap_from_frozen_seed(
    seed_inputs: SeedInputs,
    source_root: Path,
    output_root: Path,
    *,
    compare_fixed_point: bool,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    prepare_stages: bool = False,
    release_request: object | None = None,
    include_sdk_verifier: bool = False,
) -> dict[str, object]:
    if type(prepare_stages) is not bool:
        raise BootstrapError("stage preparation selection must be Boolean")
    if prepare_stages and (release_request is not None or not compare_fixed_point):
        raise BootstrapError("stage preparation requires comparison without a release")
    if include_sdk_verifier and not prepare_stages and release_request is None:
        raise BootstrapError("SDK verifier build requires stage preparation or a reviewed release")
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    seed_tools = seed_inputs.tools
    manifest = seed_inputs.manifest
    seed_provenance = _require_object(
        manifest.get("provenance"), "provenance"
    )
    checked_plan = _require_object(
        manifest.get("build_plan"), "build_plan"
    )
    plan = _checkout_build_plan(checked_plan, include_sdk_verifier=include_sdk_verifier)
    source_root = source_root.resolve()
    if output_root.is_symlink():
        raise BootstrapError("bootstrap output may not be a symlink")
    output_root = output_root.resolve()
    if not (source_root / "toolchain").is_dir():
        raise BootstrapError(f"source root has no toolchain: {source_root}")
    _logical_path(source_root, output_root)
    if output_root == source_root:
        raise BootstrapError(
            "bootstrap output may not replace the source root"
        )
    output_root.parent.mkdir(parents=True, exist_ok=True)
    _require_bootstrap_output_available(output_root)

    with tempfile.TemporaryDirectory(
        prefix=f".{output_root.name}-private-",
        dir=output_root.parent,
    ) as temporary:
        private_workspace = Path(temporary)
        source_inputs = freeze_source_inputs(
            source_root,
            plan,
            private_workspace / "source",
            windows_utf8=True,
            windows_long_paths=windows_long_paths,
            **({"windows_user_link_aliases": True} if windows_user_link_aliases else {}),
            windows_observer_workers=True,
        )
        private_source_root = source_inputs.root
        require_source_closures(source_inputs, source_root, plan)
        require_live_seed_inputs(seed_inputs)
        source_snapshot = source_inputs.inventory
        source_snapshot_digest = _source_snapshot_sha256(
            source_snapshot
        )
        runner = ToolRunner(private_source_root)
        seed_producers = {
            name: seed_tools[name] for name in (*PRODUCER_NAMES, "cupiddis")
        }
        if "cupidbuild" in seed_tools:
            seed_producers["cupidbuild"] = seed_tools["cupidbuild"]
        stage_two = _build_stage(
            runner,
            private_source_root,
            private_source_root / "stage-two",
            seed_producers,
            plan,
            "stage two",
        )
        require_source_closures(source_inputs, source_root, plan)
        require_live_seed_inputs(seed_inputs)
        stage_two_producers = stage_two.tools
        stage_three = _build_stage(
            runner,
            private_source_root,
            private_source_root / "stage-three",
            stage_two_producers,
            plan,
            "stage three",
        )
        require_source_closures(source_inputs, source_root, plan)
        require_live_seed_inputs(seed_inputs)
        stage_three_producers = stage_three.tools
        stage_four = _build_stage(
            runner,
            private_source_root,
            private_source_root / "stage-four",
            stage_three_producers,
            plan,
            "stage four",
        )
        require_source_closures(source_inputs, source_root, plan)
        require_live_seed_inputs(seed_inputs)
        raw_sources = _require_list(
            plan.get("sources"), "build_plan.sources"
        )
        source_names = [
            str(_require_object(source, "build source")["name"])
            for source in raw_sources
        ]
        comparisons = (
            _compare_stages(stage_three, stage_four, source_names)
            if compare_fixed_point
            else None
        )
        if prepare_stages:
            from tools.bootstrap_stage_release import publish_preparation
            return publish_preparation(
                source_inputs, source_root, plan,
                _windows_build_plan(plan, utf8=True, long_paths=windows_long_paths,
                                    user_link_aliases=windows_user_link_aliases, observer_workers=True),
                seed_inputs, None, (stage_two, stage_three, stage_four),
                private_workspace, output_root, "elf32",
            )
        if release_request is not None:
            from dataclasses import replace
            authority = release_request.authorize(
                source_inputs, source_root, plan,
                _windows_build_plan(plan, utf8=True, long_paths=windows_long_paths,
                                    user_link_aliases=windows_user_link_aliases, observer_workers=True),
                seed_inputs, None, stage_three, stage_four, "elf32",
            )
            seed_inputs = replace(seed_inputs, behavior_release=authority)
            runner = authority.runner(runner)
        behavior_evidence: dict[str, object] = {}
        behavior = _run_behavior_checks(
            runner,
            private_source_root,
            private_source_root,
            stage_three,
            stage_four,
            seed_inputs,
            behavior_evidence,
            source_root,
        )
        windows_runtime = behavior_evidence.get("windows_runtime")
        if not isinstance(windows_runtime, dict):
            raise BootstrapError("Windows runtime evidence is absent")
        windows_runtime_artifacts = windows_runtime.get("artifacts")
        windows_loader = windows_runtime.get("loader")
        windows_cupiddis = windows_runtime.get("cupiddis")
        windows_runtime_contract = windows_runtime.get("runtime_contract")
        windows_native_tools = windows_runtime.get("native_tools")
        if not isinstance(windows_runtime_artifacts, dict) or not isinstance(
            windows_loader, dict
        ):
            raise BootstrapError("Windows runtime evidence is malformed")
        if not isinstance(windows_cupiddis, dict) or not isinstance(
            windows_cupiddis.get("loader"), dict
        ):
            raise BootstrapError("Windows CupidDis evidence is malformed")
        if not isinstance(windows_runtime_contract, dict) or not isinstance(
            windows_runtime_contract.get("loader"), dict
        ):
            raise BootstrapError(
                "Windows runtime contract evidence is malformed"
            )
        if not isinstance(windows_native_tools, dict) or set(
            windows_native_tools
        ) != {"cupidasm", "cupidc", "cupidld", "cupidobj"}:
            raise BootstrapError("Windows native-tool evidence is malformed")
        for tool_name in ("cupidasm", "cupidc", "cupidld", "cupidobj"):
            tool_evidence = windows_native_tools.get(tool_name)
            if not isinstance(tool_evidence, dict) or not isinstance(
                tool_evidence.get("loader"), dict
            ):
                raise BootstrapError(
                    f"Windows {tool_name} evidence is malformed"
                )
        seed_matches_stage_two = _compare_seed_with_stage_two(
            seed_inputs, stage_two
        )
        report: dict[str, object] = {
            "behavior": behavior,
            "behavior_generations": ["stage-three", "stage-four"],
            "build_plan_sha256": manifest["build_plan_sha256"],
            "candidate_build_plan": plan,
            "candidate_build_plan_sha256": _build_plan_sha256(plan),
            "candidate_tools": list(CANDIDATE_TOOL_NAMES),
            "host_execution": {
                "windows_cupidasm": windows_native_tools["cupidasm"][
                    "loader"
                ],
                "windows_cupidc": windows_native_tools["cupidc"]["loader"],
                "windows_cupiddis": windows_cupiddis["loader"],
                "windows_cupidld": windows_native_tools["cupidld"]["loader"],
                "windows_loader": windows_loader,
                "windows_cupidobj": windows_native_tools["cupidobj"][
                    "loader"
                ],
                "windows_runtime_contract": (
                    windows_runtime_contract["loader"]
                ),
            },
            "initial_seed_matches_stage_two": seed_matches_stage_two,
            "platform": runner.platform_name,
            "schema": REPORT_SCHEMA,
            "seed_manifest_sha256": seed_inputs.manifest_sha256,
            "seed_source_revision": seed_provenance["source_revision"],
            "source_inputs": {
                "count": len(source_snapshot),
                "files": source_snapshot,
                "sha256": source_snapshot_digest,
            },
            "source_snapshot_sha256": source_snapshot_digest,
            "stages": {
                "stage-four": {
                    "objects": _artifact_inventory(stage_four.objects),
                    "producer_generation": "stage-three",
                    "tools": _artifact_inventory(stage_four.tools),
                },
                "stage-three": {
                    "objects": _artifact_inventory(
                        stage_three.objects
                    ),
                    "producer_generation": "stage-two",
                    "tools": _artifact_inventory(stage_three.tools),
                },
                "stage-two": {
                    "objects": _artifact_inventory(stage_two.objects),
                    "producer_generation": "checked-seed",
                    "tools": _artifact_inventory(stage_two.tools),
                },
            },
            "status": (
                "pass"
                if compare_fixed_point
                else "pending-fixed-point-author"
            ),
            "target": EXPECTED_TARGET,
            "windows_runtime": windows_runtime,
        }
        if comparisons is not None:
            report["comparisons"] = comparisons
        if release_request is not None:
            report["behavior_release"] = {
                "sha256": hashlib.sha256(release_request.payload).hexdigest(),
                "size": len(release_request.payload),
                "source_revision": release_request.source_revision,
                "source_snapshot_sha256": release_request.snapshot_sha256,
            }
        encoded_report = (
            json.dumps(
                report, indent=2, sort_keys=True, ensure_ascii=True
            )
            + "\n"
        ).encode("ascii")
        report_path = private_source_root / "bootstrap-report.json"
        temporary_report = (
            private_source_root / "bootstrap-report.json.tmp"
        )
        temporary_report.write_bytes(encoded_report)
        temporary_report.replace(report_path)

        publication_root = private_workspace / "publication"
        publication_root.mkdir(mode=0o755)
        for name in BOOTSTRAP_PUBLICATION_NAMES:
            (private_source_root / name).replace(
                publication_root / name
            )
        require_source_closures(source_inputs, source_root, plan)
        require_live_seed_inputs(seed_inputs)
        if release_request is not None:
            release_request.require_live()
        publish_bootstrap_outputs(publication_root, output_root)
        return report


def _bootstrap_windows_from_frozen_seed(
    seed_inputs: SeedInputs,
    plan_inputs: SeedInputs,
    source_root: Path,
    output_root: Path,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    prepare_stages: bool = False,
    release_request: object | None = None,
    include_sdk_verifier: bool = False,
) -> dict[str, object]:
    if type(prepare_stages) is not bool:
        raise BootstrapError("stage preparation selection must be Boolean")
    if prepare_stages and release_request is not None:
        raise BootstrapError("stage preparation does not accept a release")
    if include_sdk_verifier and not prepare_stages and release_request is None:
        raise BootstrapError("SDK verifier build requires stage preparation or a reviewed release")
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    _require_seed_pair_identity(seed_inputs, plan_inputs)
    seed_tools = seed_inputs.tools
    seed_provenance = _require_object(
        seed_inputs.manifest.get("provenance"), "provenance"
    )
    plan_provenance = _require_object(
        plan_inputs.manifest.get("provenance"), "provenance"
    )
    checked_linux_plan = _require_object(
        plan_inputs.manifest.get("build_plan"), "build_plan"
    )
    linux_plan = _checkout_build_plan(
        checked_linux_plan, include_sdk_verifier=include_sdk_verifier
    )
    native_plan = _windows_build_plan(linux_plan, utf8=True, long_paths=windows_long_paths,
        user_link_aliases=windows_user_link_aliases, observer_workers=True)
    source_root = source_root.resolve()
    if output_root.is_symlink():
        raise BootstrapError("bootstrap output may not be a symlink")
    output_root = output_root.resolve()
    if not (source_root / "toolchain").is_dir():
        raise BootstrapError(f"source root has no toolchain: {source_root}")
    _logical_path(source_root, output_root)
    if output_root == source_root:
        raise BootstrapError(
            "bootstrap output may not replace the source root"
        )
    output_root.parent.mkdir(parents=True, exist_ok=True)
    _require_bootstrap_output_available(output_root)

    with tempfile.TemporaryDirectory(
        prefix=f".{output_root.name}-private-",
        dir=output_root.parent,
    ) as temporary:
        private_workspace = Path(temporary)
        source_inputs = freeze_source_inputs(
            source_root,
            linux_plan,
            private_workspace / "source",
            windows_utf8=True,
            windows_long_paths=windows_long_paths,
            **({"windows_user_link_aliases": True} if windows_user_link_aliases else {}),
            windows_observer_workers=True,
        )
        private_source_root = source_inputs.root
        require_source_closures(
            source_inputs, source_root, linux_plan
        )
        require_live_seed_inputs(seed_inputs, plan_inputs)
        source_snapshot = source_inputs.inventory
        source_snapshot_digest = _source_snapshot_sha256(
            source_snapshot
        )
        runner = ToolRunner(private_source_root)
        seed_producers = {
            name: seed_tools[name]
            for name in (*PRODUCER_NAMES, "cupiddis", "cupidbuild") if name in seed_tools
        }
        stage_two = _build_windows_stage(
            runner,
            private_source_root,
            private_source_root / "stage-two",
            seed_producers,
            native_plan,
            "stage two",
        )
        require_source_closures(
            source_inputs, source_root, linux_plan
        )
        require_live_seed_inputs(seed_inputs, plan_inputs)
        stage_two_producers = stage_two.tools
        stage_three = _build_windows_stage(
            runner,
            private_source_root,
            private_source_root / "stage-three",
            stage_two_producers,
            native_plan,
            "stage three",
        )
        require_source_closures(
            source_inputs, source_root, linux_plan
        )
        require_live_seed_inputs(seed_inputs, plan_inputs)
        stage_three_producers = stage_three.tools
        stage_four = _build_windows_stage(
            runner,
            private_source_root,
            private_source_root / "stage-four",
            stage_three_producers,
            native_plan,
            "stage four",
        )
        require_source_closures(
            source_inputs, source_root, linux_plan
        )
        require_live_seed_inputs(seed_inputs, plan_inputs)
        raw_sources = _require_list(
            native_plan.get("sources"), "Windows build plan sources"
        )
        c_source_names = [
            str(_require_object(source, "Windows build source")["name"])
            for source in raw_sources
        ]
        raw_assembly = _require_list(
            native_plan.get("assembly_sources"),
            "Windows build plan assembly sources",
        )
        assembly_names = [
            str(
                _require_object(
                    source, "Windows assembly source"
                )["name"]
            )
            for source in raw_assembly
        ]
        comparisons = _compare_windows_stages(
            stage_three,
            stage_four,
            c_source_names,
            assembly_names,
            CANDIDATE_TOOL_NAMES,
        )
        if prepare_stages:
            from tools.bootstrap_stage_release import publish_preparation
            return publish_preparation(
                source_inputs, source_root, linux_plan, native_plan,
                plan_inputs, seed_inputs, (stage_two, stage_three, stage_four),
                private_workspace, output_root, "pe32",
            )
        if release_request is not None:
            from dataclasses import replace
            authority = release_request.authorize(
                source_inputs, source_root, linux_plan, native_plan,
                plan_inputs, seed_inputs, stage_three, stage_four, "pe32",
            )
            seed_inputs = replace(seed_inputs, behavior_release=authority)
            runner = authority.runner(runner)
        behavior = _run_native_windows_behavior_checks(
            runner,
            private_source_root,
            stage_three,
            stage_four,
            native_plan,
            seed_inputs,
            plan_inputs,
            source_root,
        )
        seed_matches_stage_two = _compare_seed_with_stage_two(
            seed_inputs, stage_two
        )
        report: dict[str, object] = {
            "behavior": behavior,
            "behavior_generations": ["stage-three", "stage-four"],
            "build_plan": native_plan,
            "build_plan_sha256": _build_plan_sha256(native_plan),
            "candidate_build_plan": native_plan,
            "candidate_build_plan_sha256": _build_plan_sha256(
                native_plan
            ),
            "candidate_tools": list(CANDIDATE_TOOL_NAMES),
            "comparisons": comparisons,
            "initial_seed_matches_stage_two": seed_matches_stage_two,
            "plan_manifest_sha256": plan_inputs.manifest_sha256,
            "plan_source_revision": plan_provenance["source_revision"],
            "platform": "windows-native",
            "schema": WINDOWS_REPORT_SCHEMA,
            "seed_manifest_sha256": seed_inputs.manifest_sha256,
            "seed_source_revision": seed_provenance["source_revision"],
            "source_inputs": {
                "count": len(source_snapshot),
                "files": source_snapshot,
                "sha256": source_snapshot_digest,
            },
            "source_snapshot_sha256": source_snapshot_digest,
            "stages": {
                "stage-four": {
                    "objects": _artifact_inventory(stage_four.objects),
                    "producer_generation": "native-stage-three",
                    "tools": _artifact_inventory(stage_four.tools),
                },
                "stage-three": {
                    "objects": _artifact_inventory(
                        stage_three.objects
                    ),
                    "producer_generation": "native-stage-two",
                    "tools": _artifact_inventory(stage_three.tools),
                },
                "stage-two": {
                    "objects": _artifact_inventory(stage_two.objects),
                    "producer_generation": "checked-windows-execution-seed",
                    "tools": _artifact_inventory(stage_two.tools),
                },
            },
            "status": "pass",
            "target": EXPECTED_WINDOWS_TARGET,
        }
        if release_request is not None:
            report["behavior_release"] = {
                "sha256": hashlib.sha256(release_request.payload).hexdigest(),
                "size": len(release_request.payload),
                "source_revision": release_request.source_revision,
                "source_snapshot_sha256": release_request.snapshot_sha256,
            }
        encoded_report = (
            json.dumps(
                report, indent=2, sort_keys=True, ensure_ascii=True
            )
            + "\n"
        ).encode("ascii")
        report_path = private_source_root / "bootstrap-report.json"
        temporary_report = (
            private_source_root / "bootstrap-report.json.tmp"
        )
        temporary_report.write_bytes(encoded_report)
        temporary_report.replace(report_path)

        publication_root = private_workspace / "publication"
        publication_root.mkdir(mode=0o755)
        for name in BOOTSTRAP_PUBLICATION_NAMES:
            (private_source_root / name).replace(
                publication_root / name
            )
        require_source_closures(
            source_inputs, source_root, linux_plan
        )
        require_live_seed_inputs(seed_inputs, plan_inputs)
        if release_request is not None:
            release_request.require_live()
        publish_bootstrap_outputs(publication_root, output_root)
        return report


def bootstrap_windows_from_seed(
    manifest_path: Path,
    plan_manifest_path: Path,
    source_root: Path,
    output_root: Path,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    seed_release_path: Path | None = None,
) -> dict[str, object]:
    """Build three native PE generations from the checked Windows seed."""
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    with tempfile.TemporaryDirectory(
        prefix="cupid-windows-bootstrap-inputs-"
    ) as temporary:
        temporary_root = Path(temporary)
        seed_inputs = freeze_seed_inputs(
            manifest_path, temporary_root / "execution-seed"
        )
        if seed_inputs.manifest.get("schema") not in (
            WINDOWS_SEED_SCHEMA,
            PROMOTED_WINDOWS_SEED_SCHEMA,
        ):
            raise BootstrapError(
                "native Windows bootstrap requires a Windows execution seed"
            )
        plan_inputs = freeze_seed_inputs(
            plan_manifest_path, temporary_root / "plan-seed"
        )
        if plan_inputs.manifest.get("schema") not in (
            SEED_SCHEMA,
            PROMOTED_SEED_SCHEMA,
        ):
            raise BootstrapError(
                "native Windows bootstrap requires a Linux build-plan seed"
            )
        _require_seed_pair_identity(seed_inputs, plan_inputs)
        if os.name != "nt":
            raise BootstrapError(
                "native Windows bootstrap requires a Windows host"
            )
        release_request = None
        if seed_release_path is not None:
            from tools.bootstrap_stage_release import capture_seed_behavior_release
            release_request = capture_seed_behavior_release(seed_release_path, plan_inputs, seed_inputs)
        return _bootstrap_windows_from_frozen_seed(
            seed_inputs,
            plan_inputs,
            source_root,
            output_root,
            **({"windows_long_paths": True} if windows_long_paths else {}),
            windows_user_link_aliases=windows_user_link_aliases,
            **({"release_request": release_request} if release_request is not None else {}),
        )


def _bootstrap_from_seed_with_policy(
    manifest_path: Path,
    source_root: Path,
    output_root: Path,
    *,
    compare_fixed_point: bool,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    release_request: object | None = None,
    seed_release_path: Path | None = None,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    if release_request is not None and seed_release_path is not None:
        raise BootstrapError("behavior authority selections are mutually exclusive")
    with tempfile.TemporaryDirectory(
        prefix="cupid-bootstrap-seed-inputs-"
    ) as temporary:
        seed_inputs = freeze_seed_inputs(
            manifest_path, Path(temporary)
        )
        if seed_inputs.manifest.get("schema") not in (
            SEED_SCHEMA,
            PROMOTED_SEED_SCHEMA,
        ):
            raise BootstrapError(
                "the native Windows execution seed cannot drive the "
                "Linux fixed-point bootstrap"
            )
        if seed_release_path is not None:
            from tools.bootstrap_stage_release import capture_seed_behavior_release
            release_request = capture_seed_behavior_release(seed_release_path, seed_inputs)
        return _bootstrap_from_frozen_seed(
            seed_inputs,
            source_root,
            output_root,
            compare_fixed_point=compare_fixed_point,
            windows_long_paths=windows_long_paths,
            windows_user_link_aliases=windows_user_link_aliases,
            **({"release_request": release_request} if release_request is not None else {}),
        )



def bootstrap_from_seed(
    manifest_path: Path,
    source_root: Path,
    output_root: Path,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    seed_release_path: Path | None = None,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    return _bootstrap_from_seed_with_policy(
        manifest_path,
        source_root,
        output_root,
        windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        compare_fixed_point=True,
        **({"seed_release_path": seed_release_path} if seed_release_path is not None else {}),
    )


def _bootstrap_for_manifest_author(
    manifest_path: Path,
    source_root: Path,
    output_root: Path,
    *,
    windows_long_paths: bool = False,
    windows_user_link_aliases: bool = True,
    release_request: object | None = None,
) -> dict[str, object]:
    if type(windows_user_link_aliases) is not bool:
        raise BootstrapError("Windows user-link alias selection must be Boolean")
    if type(windows_long_paths) is not bool:
        raise BootstrapError("Windows long-path selection must be Boolean")
    return _bootstrap_from_seed_with_policy(
        manifest_path,
        source_root,
        output_root,
        windows_long_paths=windows_long_paths,
        windows_user_link_aliases=windows_user_link_aliases,
        compare_fixed_point=False,
        **({"release_request": release_request} if release_request is not None else {}),
    )



def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Verify and consume the checked Cupid Toolchain seed."
    )
    subparsers = parser.add_subparsers(dest="command", required=True)
    verify = subparsers.add_parser(
        "verify", help="verify the checked seed without executing it"
    )
    verify.add_argument("--manifest", required=True, type=Path)
    bootstrap = subparsers.add_parser(
        "bootstrap",
        help="build through stage four and compare the last two stages",
    )
    bootstrap.add_argument("--manifest", required=True, type=Path)
    bootstrap.add_argument("--root", required=True, type=Path)
    bootstrap.add_argument("--output", required=True, type=Path)
    bootstrap.add_argument("--seed-release", type=Path,
        help="reuse an explicitly reviewed cohort only when both rebuilt tool stages match its bytes")
    bootstrap.add_argument(
        "--windows-long-paths", action="store_true",
        help="capture the 77-file Windows long-path profile for paired proofs",
    )
    windows_bootstrap = subparsers.add_parser(
        "bootstrap-windows",
        help=(
            "build through native Windows stage four and compare the last "
            "two stages"
        ),
    )
    windows_bootstrap.add_argument(
        "--manifest", required=True, type=Path
    )
    windows_bootstrap.add_argument(
        "--plan-manifest", required=True, type=Path
    )
    windows_bootstrap.add_argument("--root", required=True, type=Path)
    windows_bootstrap.add_argument("--output", required=True, type=Path)
    windows_bootstrap.add_argument("--seed-release", type=Path,
        help="reuse an explicitly reviewed paired cohort only when both rebuilt tool stages match its bytes")
    windows_bootstrap.add_argument(
        "--windows-long-paths", action="store_true",
        help="capture the 77-file Windows long-path profile for paired proofs",
    )
    for command_parser in (bootstrap, windows_bootstrap):
        command_parser.add_argument("--windows-user-link-aliases", action=argparse.BooleanOptionalAction, default=True,
            help="capture the exact Windows directory-alias user-link profile")
    run = subparsers.add_parser(
        "run",
        help="verify, freeze, and run one checked-seed tool",
    )
    run.add_argument("--manifest", required=True, type=Path)
    run.add_argument("--root", required=True, type=Path)
    run.add_argument(
        "--tool", required=True, choices=CANDIDATE_TOOL_NAMES
    )
    run.add_argument("--timeout", type=int, default=300)
    run.add_argument("tool_arguments", nargs=argparse.REMAINDER)
    return parser


def main(argv: list[str] | None = None) -> int:
    arguments = _build_parser().parse_args(argv)
    try:
        if arguments.command == "verify":
            seed = verify_seed_inputs(arguments.manifest)
            target = _require_object(seed.manifest.get("target"), "target")
            operating_system = str(target["operating_system"]).title()
            print(
                f"checked i386 {operating_system} seed: ok "
                f"({len(seed.tools)} tools)"
            )
            return 0
        if arguments.command == "bootstrap":
            bootstrap_from_seed(
                arguments.manifest, arguments.root, arguments.output,
                windows_long_paths=arguments.windows_long_paths,
                windows_user_link_aliases=arguments.windows_user_link_aliases,
                **({"seed_release_path": arguments.seed_release} if arguments.seed_release is not None else {}),
            )
            print(
                "checked i386 Linux bootstrap: ok "
                "(stage three equals stage four)"
            )
            return 0
        if arguments.command == "bootstrap-windows":
            bootstrap_windows_from_seed(
                arguments.manifest,
                arguments.plan_manifest,
                arguments.root,
                arguments.output,
                windows_long_paths=arguments.windows_long_paths,
                windows_user_link_aliases=arguments.windows_user_link_aliases,
                **({"seed_release_path": arguments.seed_release} if arguments.seed_release is not None else {}),
            )
            print(
                "checked i386 Windows bootstrap: ok "
                "(native stage three equals stage four)"
            )
            return 0
        if arguments.command == "run":
            tool_arguments = list(arguments.tool_arguments)
            if tool_arguments[:1] == ["--"]:
                tool_arguments = tool_arguments[1:]
            result = run_seed_tool(
                arguments.manifest,
                arguments.root,
                arguments.tool,
                tool_arguments,
                timeout=arguments.timeout,
            )
            sys.stdout.write(result.stdout or "")
            sys.stderr.write(result.stderr or "")
            return result.returncode
    except BootstrapError as error:
        if arguments.command == "verify":
            prefix = "bootstrap seed verification failed"
        elif arguments.command == "run":
            prefix = "checked seed tool failed"
        elif arguments.command == "bootstrap-windows":
            prefix = "checked Windows bootstrap failed"
        else:
            prefix = "checked bootstrap failed"
        print(f"{prefix}: {error}", file=sys.stderr)
        return 1
    raise AssertionError(f"unhandled command: {arguments.command}")


if __name__ == "__main__":
    raise SystemExit(main())
