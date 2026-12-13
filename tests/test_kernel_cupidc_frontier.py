## @file
#  @brief Verify the checked compiler against the kernel source and input manifest.
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from tools import kernel_cupidc_frontier as frontier

from tests.checkout import guest_project_root
from tests.kernel_cupidc_frontier_fixtures import (
    BOUNDARY_DIAGNOSTICS,
    FRONTIER_TIMEOUT_SECONDS,
    FRONTIER_TOOL,
    KERNEL_I386_PROFILE,
    KERNEL_SOURCES,
    PORT_IO_SOURCES,
    REPO_ROOT,
    SEED_MANIFEST,
    SOURCE_DRIVEN_SOURCES,
    _valid_elf32_object,
    _write_fake_compiler,
)


FRONTIER_INPUT_FINGERPRINT = (
    567,
    '0672916b372481c14ad4763636abac8a00cfd75a182a60e9c8b87d39aa71adbd',
)


class WslPrivateDirectoryTests(unittest.TestCase):
    def test_exact_frontier_directory_is_accepted(self):
        self.assertEqual(
            frontier._validated_wsl_private_directory(
                "/tmp/cupid-kernel-frontier.ABC123\n"
            ),
            "/tmp/cupid-kernel-frontier.ABC123",
        )

    def test_broad_or_malformed_cleanup_targets_are_rejected(self):
        invalid = (
            "/",
            "/tmp",
            "/tmp/cupid-kernel-frontier.ABC123/../other",
            "/tmp/cupid-kernel-frontier.ABC12!",
            "/tmp/cupid-kernel-frontier.ABC123 extra",
            "/tmp/other-frontier.ABC123",
            (
                "/tmp/cupid-kernel-frontier.ABC123\n"
                "/tmp/cupid-kernel-frontier.DEF456\n"
            ),
        )
        for value in invalid:
            with self.subTest(value=value), self.assertRaisesRegex(
                frontier.FrontierError,
                "invalid private seed directory",
            ):
                frontier._validated_wsl_private_directory(value)


class FrontierInputSnapshotTests(unittest.TestCase):
    def test_checked_source_inventory_matches_its_fingerprint(self):
        snapshot = frontier._capture_input_snapshot(guest_project_root(REPO_ROOT))
        self.assertEqual(
            (len(snapshot), frontier._snapshot_sha256(snapshot)),
            FRONTIER_INPUT_FINGERPRINT,
        )

    def test_source_hash_canonicalizes_crlf(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            lf = root / "lf.h"
            crlf = root / "crlf.h"
            lf.write_bytes(b"first\nsecond\n")
            crlf.write_bytes(b"first\r\nsecond\r\n")

            self.assertEqual(
                frontier._source_sha256(lf),
                frontier._source_sha256(crlf),
            )
            self.assertEqual(
                frontier._source_sha256(lf),
                hashlib.sha256(b"first\nsecond\n").hexdigest(),
            )

    def test_source_hash_canonicalizes_lone_carriage_returns(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            lf = root / "lf.h"
            cr = root / "cr.h"
            lf.write_bytes(b"first\nsecond\n")
            cr.write_bytes(b"first\rsecond\n")

            self.assertEqual(
                frontier._source_sha256(lf),
                frontier._source_sha256(cr),
            )
            self.assertEqual(
                frontier._source_sha256(cr),
                hashlib.sha256(b"first\nsecond\n").hexdigest(),
            )

    def test_input_inventory_ignores_private_compiler_staging_headers(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            tracked = root / "kernel" / "core" / "types.h"
            tracked.parent.mkdir(parents=True)
            tracked.write_text("typedef unsigned int uint32_t;\n")
            private = (
                root
                / "kernel"
                / "cpu"
                / ".ksyms_data.o.cupidc-private"
                / "kernel"
                / "core"
                / "types.h"
            )
            private.parent.mkdir(parents=True)
            private.write_text("typedef unsigned int private_uint32_t;\n")

            inputs = frontier._input_paths(root)

            self.assertIn(tracked, inputs)
            self.assertNotIn(private, inputs)


class FrontierPublicationTests(unittest.TestCase):
    def test_transient_permission_error_retries_atomic_publication(self):
        with tempfile.TemporaryDirectory() as temporary:
            parent = Path(temporary)
            output = parent / "frontier"
            real_replace = frontier.os.replace
            attempts = []

            def replace(source, destination):
                attempts.append((Path(source), Path(destination)))
                if len(attempts) < 3:
                    raise PermissionError(13, "frontier still busy")
                real_replace(source, destination)

            with (
                mock.patch.object(
                    frontier.os,
                    "replace",
                    side_effect=replace,
                ),
                mock.patch.object(frontier.time, "sleep") as sleep,
            ):
                with frontier._staged_output(output) as staging:
                    (staging / "manifest.json").write_text(
                        "{}\n",
                        encoding="utf-8",
                    )

            self.assertEqual(len(attempts), 3)
            self.assertEqual(
                [call.args[0] for call in sleep.call_args_list],
                list(frontier.PUBLISH_RETRY_DELAYS_SECONDS[:2]),
            )
            self.assertEqual(
                (output / "manifest.json").read_text(encoding="utf-8"),
                "{}\n",
            )

    def test_persistent_permission_error_fails_without_publication(self):
        with tempfile.TemporaryDirectory() as temporary:
            output = Path(temporary) / "frontier"
            denied = PermissionError(13, "frontier remains busy")

            with (
                mock.patch.object(
                    frontier.os,
                    "replace",
                    side_effect=denied,
                ) as replace,
                mock.patch.object(frontier.time, "sleep") as sleep,
                self.assertRaisesRegex(
                    frontier.FrontierError,
                    "could not publish frontier directory",
                ),
            ):
                with frontier._staged_output(output):
                    pass

            self.assertEqual(
                replace.call_count,
                len(frontier.PUBLISH_RETRY_DELAYS_SECONDS) + 1,
            )
            self.assertEqual(
                [call.args[0] for call in sleep.call_args_list],
                list(frontier.PUBLISH_RETRY_DELAYS_SECONDS),
            )
            self.assertFalse(output.exists())


class FrontierElfValidationTests(unittest.TestCase):
    def test_program_headers_are_rejected(self):
        malformed = bytearray(_valid_elf32_object())
        struct.pack_into("<I", malformed, 28, 52)
        struct.pack_into("<H", malformed, 42, 32)
        struct.pack_into("<H", malformed, 44, 1)

        with self.assertRaisesRegex(
            frontier.FrontierError,
            "unexpectedly has program headers",
        ):
            frontier._validate_elf32_header(malformed)

    def test_missing_required_string_table_section_is_rejected(self):
        malformed = bytearray(_valid_elf32_object())
        section_offset = struct.unpack_from("<I", malformed, 32)[0]
        struct.pack_into("<I", malformed, section_offset + 4 * 40, 0)

        with self.assertRaisesRegex(
            frontier.FrontierError,
            r"missing required section \.strtab",
        ):
            frontier._validate_elf32_header(malformed)

    def test_missing_symbol_table_is_rejected(self):
        malformed = bytearray(_valid_elf32_object())
        section_offset = struct.unpack_from("<I", malformed, 32)[0]
        struct.pack_into("<I", malformed, section_offset + 3 * 40 + 4, 1)

        with self.assertRaisesRegex(
            frontier.FrontierError,
            "has no symbol table",
        ):
            frontier._validate_elf32_header(malformed)


class DefaultSeedExecutionTests(unittest.TestCase):
    def test_windows_default_uses_a_frozen_native_seed_without_wsl(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            manifest = root / "bootstrap/seeds/i386-windows/manifest.json"
            captured = []

            def freeze(selected, snapshot):
                self.assertEqual(selected, manifest)
                frozen = snapshot / "cupidc.exe"
                frozen.write_bytes(b"native checked seed")
                captured.append(frozen)
                return mock.Mock(tools={"cupidc": frozen}, manifest_sha256="c" * 64)

            with (
                mock.patch.object(frontier.os, "name", "nt"),
                mock.patch.object(frontier, "freeze_seed_inputs", side_effect=freeze),
                mock.patch.object(frontier.shutil, "which", side_effect=AssertionError("WSL selected")),
                mock.patch.object(frontier.subprocess, "run", side_effect=AssertionError("bridge selected")),
            ):
                with frontier._default_seed_execution(root) as execution:
                    prefix, compiler_root, provenance = execution
                    self.assertEqual(prefix, [str(captured[0])])
                    self.assertEqual(compiler_root, str(root))
                    self.assertEqual(captured[0].read_bytes(), b"native checked seed")
                    self.assertEqual(provenance["compiler"]["seed_manifest_sha256"], "c" * 64)
            self.assertFalse(captured[0].exists())

    def test_explicit_windows_seed_is_rejected_on_a_posix_host(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()

            def freeze(_manifest, snapshot):
                frozen = snapshot / "cupidc.exe"
                frozen.write_bytes(b"native checked seed")
                return mock.Mock(tools={"cupidc": frozen}, manifest_sha256="c" * 64)

            with (
                mock.patch.object(frontier.os, "name", "posix"),
                mock.patch.object(frontier, "freeze_seed_inputs", side_effect=freeze),
                mock.patch.object(frontier.subprocess, "run", side_effect=AssertionError("foreign image executed")),
            ):
                with self.assertRaisesRegex(frontier.FrontierError, "Windows seed requires a Windows host"):
                    with frontier._default_seed_execution(root, root / "windows/manifest.json"):
                        self.fail("foreign seed was accepted")

    def test_invalid_native_seed_does_not_fall_back_to_wsl(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            with (
                mock.patch.object(frontier.os, "name", "nt"),
                mock.patch.object(frontier, "freeze_seed_inputs", side_effect=frontier.BootstrapError("invalid seed")),
                mock.patch.object(frontier.shutil, "which") as which,
            ):
                with self.assertRaisesRegex(frontier.FrontierError, "checked seed verification failed: invalid seed"):
                    with frontier._default_seed_execution(root):
                        self.fail("invalid seed was accepted")
                which.assert_not_called()

    def test_seed_manifest_cannot_be_combined_with_unchecked_execution(self):
        arguments = frontier._parse_arguments([
            "--seed-manifest", "checked/manifest.json", "--output-dir", "output"])
        self.assertEqual(arguments.seed_manifest, Path("checked/manifest.json"))
        for selection in (
            ["--compiler", "compiler"],
            ["--compiler-host-path", "compiler"],
            ["--runner", "runner"],
            ["--runner-arg", "argument"],
        ):
            with self.subTest(selection=selection), mock.patch.object(frontier.sys, "stderr"):
                with self.assertRaises(SystemExit) as error:
                    frontier._parse_arguments([
                        "--seed-manifest", "checked/manifest.json", "--output-dir", "output", *selection])
                self.assertEqual(error.exception.code, 2)

    def test_compiler_host_path_alone_selects_explicit_execution(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            compiler = root / "explicit-cupidc"
            compiler.write_bytes(b"explicit compiler fixture")
            arguments = frontier._parse_arguments(
                [
                    "--root",
                    str(root),
                    "--compiler-host-path",
                    str(compiler),
                    "--output-dir",
                    str(root / "frontier"),
                ]
            )

            with (
                mock.patch.object(
                    frontier,
                    "_default_seed_execution",
                    side_effect=AssertionError("default seed selected"),
                ),
                mock.patch.object(frontier, "_execute_frontier") as execute,
            ):
                frontier._run_frontier(arguments)

            execute.assert_called_once()
            self.assertEqual(
                execute.call_args.args[4]["compiler"]["mode"],
                "explicit",
            )

    def test_cli_freezes_an_explicit_portable_compiler(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
                timeout=60,
            )

            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(
                result.stdout,
                "kernel CupidC frontier: ok "
                f"({len(KERNEL_SOURCES)} sources, 0 boundaries)\n",
            )
            self.assertEqual(result.stderr, "")
            manifest = json.loads(
                (root / "frontier" / "manifest.json").read_text(encoding="utf-8")
            )
            profile_encoding = json.dumps(
                KERNEL_I386_PROFILE,
                ensure_ascii=True,
                separators=(",", ":"),
            ).encode("ascii")
            self.assertEqual(
                manifest["provenance"],
                {
                    "compiler": {
                        "mode": "explicit",
                        "sha256": hashlib.sha256(
                            compiler.read_bytes()
                        ).hexdigest(),
                        "size": compiler.stat().st_size,
                    },
                    "profile": {
                        "arguments": KERNEL_I386_PROFILE,
                        "name": "KERNEL_I386",
                        "sha256": hashlib.sha256(profile_encoding).hexdigest(),
                    },
                },
            )

    def test_linux_seed_is_staged_executable_and_removed(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            seed = root / "bootstrap" / "seeds" / "i386-linux" / "cupidc.elf"
            seed.parent.mkdir(parents=True)
            seed.write_bytes(b"checked seed")

            def freeze(_manifest, snapshot):
                frozen = snapshot / "cupidc.elf"
                frozen.write_bytes(seed.read_bytes())
                frozen.chmod(0o700)
                return mock.Mock(
                    tools={"cupidc": frozen},
                    manifest_sha256="a" * 64,
                )

            with (
                mock.patch.object(frontier.os, "name", "posix"),
                mock.patch.object(
                    frontier,
                    "freeze_seed_inputs",
                    side_effect=freeze,
                ),
                mock.patch.object(
                    type(root),
                    "chmod",
                    autospec=True,
                ) as chmod,
            ):
                with frontier._default_seed_execution(root) as execution:
                    command_prefix, compiler_root, provenance = execution
                    staged_seed = type(root)(command_prefix[0])
                    self.assertEqual(compiler_root, str(root))
                    self.assertEqual(staged_seed.read_bytes(), b"checked seed")
                    self.assertEqual(
                        provenance["compiler"]["seed_manifest_sha256"],
                        "a" * 64,
                    )
                    chmod.assert_called_once_with(staged_seed, 0o700)

            self.assertFalse(staged_seed.exists())

    def test_explicit_linux_seed_is_staged_in_wsl_tmp_and_removed(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td).resolve()
            seed = root / "bootstrap" / "seeds" / "i386-linux" / "cupidc.elf"
            seed.parent.mkdir(parents=True)
            seed.write_bytes(b"checked seed")
            calls = []

            def freeze(_manifest, snapshot):
                frozen = snapshot / "cupidc.elf"
                frozen.write_bytes(seed.read_bytes())
                return mock.Mock(
                    tools={"cupidc": frozen},
                    manifest_sha256="b" * 64,
                )

            def fake_run(command, **_kwargs):
                calls.append(command)
                if "wslpath" in command:
                    translated = (
                        "/mnt/repository/cupidc.elf"
                        if str(command[-1]).endswith("cupidc.elf")
                        else "/mnt/repository"
                    )
                    return subprocess.CompletedProcess(
                        command,
                        0,
                        stdout=translated + "\n",
                        stderr="",
                    )
                if "mktemp -d" in " ".join(command):
                    return subprocess.CompletedProcess(
                        command,
                        0,
                        stdout="/tmp/cupid-kernel-frontier.ABC123\n",
                        stderr="",
                    )
                return subprocess.CompletedProcess(
                    command,
                    0,
                    stdout="",
                    stderr="",
                )

            with (
                mock.patch.object(frontier.os, "name", "nt"),
                mock.patch.object(frontier.shutil, "which", return_value="wsl"),
                mock.patch.object(
                    frontier,
                    "freeze_seed_inputs",
                    side_effect=freeze,
                ),
                mock.patch.object(
                    frontier.subprocess,
                    "run",
                    side_effect=fake_run,
                ),
            ):
                with frontier._default_seed_execution(
                    root, seed.parent / "manifest.json"
                ) as execution:
                    command_prefix, compiler_root, provenance = execution
                    self.assertEqual(command_prefix[:2], ["wsl", "-e"])
                    staged_seed = command_prefix[2]
                    self.assertEqual(
                        staged_seed,
                        "/tmp/cupid-kernel-frontier.ABC123/tool",
                    )
                    self.assertEqual(compiler_root, "/mnt/repository")
                    self.assertEqual(
                        provenance["compiler"]["seed_manifest_sha256"],
                        "b" * 64,
                    )

            self.assertEqual(calls[2][:3], ["wsl", "-e", "sh"])
            self.assertIn("/mnt/repository/cupidc.elf", calls[2])
            self.assertIn("mktemp -d", calls[2][4])
            self.assertIn(
                "/tmp/cupid-kernel-frontier.XXXXXX",
                calls[2][4],
            )
            self.assertNotIn("TMPDIR", calls[2][4])
            self.assertEqual(
                calls[-1],
                [
                    "wsl",
                    "-e",
                    "rm",
                    "-rf",
                    "--",
                    "/tmp/cupid-kernel-frontier.ABC123",
                ],
            )


class KernelCupidCFrontierCliTests(unittest.TestCase):
    def test_nonpositive_worker_count_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            output = Path(td) / "out"
            result = subprocess.run(
                [sys.executable, str(FRONTIER_TOOL), "--jobs", "0", "--output-dir", str(output)],
                capture_output=True, text=True,
            )
            self.assertEqual(result.returncode, 2)
            self.assertIn("--jobs must be positive", result.stderr)
            self.assertFalse(output.exists())

    def test_duplicate_object_stems_are_rejected_case_insensitively(self):
        with self.assertRaisesRegex(
            frontier.FrontierError,
            (
                "frontier object name collision: "
                "drivers/Shared.c and kernel/shared.c both use shared.o"
            ),
        ):
            frontier._require_unique_object_names(
                ("drivers/Shared.c", "kernel/shared.c")
            )

    def test_output_path_must_be_a_directory(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            output = root / "frontier"
            output.write_text("not a directory\n", encoding="utf-8")

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "")
            self.assertIn(
                f"output path is not a directory: {output}",
                result.stderr,
            )

    def test_unexpected_crypto_source_is_rejected_before_publication(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            unexpected = root / "kernel" / "crypto" / "new_cipher.c"
            unexpected.write_text("int new_cipher;\n", encoding="utf-8")
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel crypto source inventory differs",
                result.stderr,
            )
            self.assertIn(
                "kernel/crypto/new_cipher.c",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_exact_approved_cohort_compiles_twice_with_matching_objects(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            fixture = _valid_elf32_object()
            (root / "fixture.o").write_bytes(fixture)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--jobs", "4",
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(
                result.stdout,
                "kernel CupidC frontier: ok "
                f"({len(KERNEL_SOURCES)} sources, 0 boundaries)\n",
            )
            self.assertEqual(result.stderr, "")

            manifest = json.loads(
                (output / "manifest.json").read_text(encoding="utf-8")
            )
            self.assertEqual(
                manifest["schema"],
                "cupid.kernel-cupidc-frontier.v1",
            )
            self.assertEqual(
                [entry["source"] for entry in manifest["sources"]],
                KERNEL_SOURCES,
            )
            self.assertEqual(
                manifest["boundaries"],
                [
                    {
                        "source": source,
                        "line": line,
                        "code": code,
                        "message": message,
                        "source_sha256": frontier._source_sha256(
                            root / source
                        ),
                    }
                    for source, (line, code, message) in (BOUNDARY_DIAGNOSTICS.items())
                ],
            )
            self.assertEqual(list((output / "negative").iterdir()), [])
            self.assertEqual(
                manifest["input_snapshot"]["count"],
                len(KERNEL_SOURCES),
            )
            self.assertEqual(
                len(manifest["input_snapshot"]["files"]),
                len(KERNEL_SOURCES),
            )
            self.assertEqual(
                len(manifest["input_snapshot"]["sha256"]),
                64,
            )
            profile_encoding = json.dumps(
                KERNEL_I386_PROFILE,
                ensure_ascii=True,
                separators=(",", ":"),
            ).encode("ascii")
            self.assertEqual(
                manifest["provenance"],
                {
                    "compiler": {
                        "mode": "explicit",
                        "sha256": hashlib.sha256(compiler.read_bytes()).hexdigest(),
                        "size": compiler.stat().st_size,
                    },
                    "profile": {
                        "arguments": KERNEL_I386_PROFILE,
                        "name": "KERNEL_I386",
                        "sha256": hashlib.sha256(profile_encoding).hexdigest(),
                    },
                },
            )
            expected_hash = hashlib.sha256(fixture).hexdigest()
            for source in KERNEL_SOURCES:
                name = Path(source).stem + ".o"
                first = output / "first" / name
                second = output / "second" / name
                self.assertEqual(first.read_bytes(), fixture)
                self.assertEqual(second.read_bytes(), fixture)
                entry = next(
                    item for item in manifest["sources"] if item["source"] == source
                )
                self.assertEqual(entry["size"], len(fixture))
                self.assertEqual(entry["object_sha256"], expected_hash)
                self.assertEqual(
                    entry["source_sha256"],
                    frontier._source_sha256(root / source),
                )

    def test_missing_approved_smp_source_is_rejected_before_publication(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "kernel" / "smp" / "acpi.cc").unlink()
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "approved kernel source is not a file: "
                "kernel/smp/acpi.cc",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_missing_approved_port_io_source_is_rejected_before_publication(
        self,
    ):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "drivers" / "ata.cc").unlink()
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "approved kernel source is not a file: drivers/ata.cc",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_truncated_elf32_section_table_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object()[:-1])
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "")
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object has a truncated section header table",
                result.stderr,
            )

    def test_section_payload_outside_object_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            struct.pack_into(
                "<II",
                malformed,
                section_offset + 40 + 16,
                len(malformed) - 2,
                8,
            )
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object section 1 payload is outside the file",
                result.stderr,
            )

    def test_symbol_name_outside_string_table_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            symbol_offset = struct.unpack_from(
                "<I",
                malformed,
                section_offset + 3 * 40 + 16,
            )[0]
            struct.pack_into("<I", malformed, symbol_offset + 16, 0xFFFFFFFF)
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object symbol 1 has an invalid name",
                result.stderr,
            )

    def test_relocation_symbol_outside_symbol_table_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            relocation_offset = struct.unpack_from(
                "<I",
                malformed,
                section_offset + 2 * 40 + 16,
            )[0]
            struct.pack_into(
                "<I",
                malformed,
                relocation_offset + 4,
                (99 << 8) | 1,
            )
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object relocation 0 has an invalid symbol",
                result.stderr,
            )

    def test_relocation_type_outside_cupidc_contract_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            relocation_offset = struct.unpack_from(
                "<I",
                malformed,
                section_offset + 2 * 40 + 16,
            )[0]
            struct.pack_into(
                "<I",
                malformed,
                relocation_offset + 4,
                (2 << 8) | 42,
            )
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object relocation 0 uses unsupported i386 type 42",
                result.stderr,
            )

    def test_explicit_addend_relocation_section_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            struct.pack_into("<I", malformed, section_offset + 2 * 40 + 4, 4)
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "emitted object relocation section 2 uses RELA",
                result.stderr,
            )

    def test_absolute_relocation_addend_selects_a_static_subobject(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            text_offset = struct.unpack_from(
                "<I",
                malformed,
                section_offset + 40 + 16,
            )[0]
            struct.pack_into("<i", malformed, text_offset, 4)
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue((root / "frontier" / "manifest.json").is_file())

    def test_pc_relative_relocation_addend_outside_contract_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            malformed = bytearray(_valid_elf32_object())
            section_offset = struct.unpack_from("<I", malformed, 32)[0]
            text_offset = struct.unpack_from(
                "<I",
                malformed,
                section_offset + 40 + 16,
            )[0]
            struct.pack_into("<i", malformed, text_offset + 4, 4)
            (root / "fixture.o").write_bytes(malformed)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "drivers/ata.cc produced invalid ELF32: "
                "PC-relative relocation addend is 4, expected -4",
                result.stderr,
            )

    def test_failed_approved_compile_cannot_publish_the_frontier(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    "if source in BOUNDARIES:\n",
                    (
                        'if source == "/kernel/smp/acpi.cc":\n'
                        '    destination = root / output.lstrip("/")\n'
                        "    destination.parent.mkdir("
                        "parents=True, exist_ok=True)\n"
                        '    destination.write_bytes(b"partial")\n'
                        '    sys.stderr.write("forced compile failure\\n")\n'
                        "    raise SystemExit(1)\n"
                        "\n"
                        "if source in BOUNDARIES:\n"
                    ),
                    1,
                ),
                encoding="utf-8",
            )

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel/smp/acpi.cc did not compile: "
                "forced compile failure",
                result.stderr,
            )
            self.assertFalse((root / "frontier").exists())

    def test_late_port_io_compile_failure_cannot_publish_the_frontier(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    "if source in BOUNDARIES:\n",
                    (
                        'if source == "/kernel/usb/uhci.cc":\n'
                        '    destination = root / output.lstrip("/")\n'
                        "    destination.parent.mkdir("
                        "parents=True, exist_ok=True)\n"
                        '    destination.write_bytes(b"partial")\n'
                        '    sys.stderr.write("forced late failure\\n")\n'
                        "    raise SystemExit(1)\n"
                        "\n"
                        "if source in BOUNDARIES:\n"
                    ),
                    1,
                ),
                encoding="utf-8",
            )
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel/usb/uhci.cc did not compile: forced late failure",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_nondeterministic_smp_object_cannot_publish_the_frontier(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            first = _valid_elf32_object()
            second = bytearray(first)
            symbol_name = second.find(b"entry")
            self.assertGreaterEqual(symbol_name, 0)
            second[symbol_name] = ord("E")
            (root / "fixture.o").write_bytes(first)
            (root / "fixture-second.o").write_bytes(second)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    'shutil.copyfile(root / "fixture.o", destination)\n',
                    (
                        'if source == "/kernel/smp/acpi.cc":\n'
                        '    marker = root / "acpi-first.done"\n'
                        "    fixture = (\n"
                        '        root / "fixture-second.o"\n'
                        "        if marker.exists()\n"
                        '        else root / "fixture.o"\n'
                        "    )\n"
                        '    marker.write_text("seen\\n", encoding="utf-8")\n'
                        "else:\n"
                        '    fixture = root / "fixture.o"\n'
                        "shutil.copyfile(fixture, destination)\n"
                    ),
                    1,
                ),
                encoding="utf-8",
            )
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel/smp/acpi.cc object output is not deterministic",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_nondeterministic_port_io_object_cannot_publish_the_frontier(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            first = _valid_elf32_object()
            second = bytearray(first)
            symbol_name = second.find(b"entry")
            self.assertGreaterEqual(symbol_name, 0)
            second[symbol_name] = ord("E")
            (root / "fixture.o").write_bytes(first)
            (root / "fixture-second.o").write_bytes(second)
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    'shutil.copyfile(root / "fixture.o", destination)\n',
                    (
                        'if source == "/kernel/lang/shell.cc":\n'
                        '    marker = root / "shell-first.done"\n'
                        "    fixture = (\n"
                        '        root / "fixture-second.o"\n'
                        "        if marker.exists()\n"
                        '        else root / "fixture.o"\n'
                        "    )\n"
                        '    marker.write_text("seen\\n", encoding="utf-8")\n'
                        "else:\n"
                        '    fixture = root / "fixture.o"\n'
                        "shutil.copyfile(fixture, destination)\n"
                    ),
                    1,
                ),
                encoding="utf-8",
            )
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel/lang/shell.cc object output is not deterministic",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_success_without_an_object_is_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    'shutil.copyfile(root / "fixture.o", destination)\n',
                    "raise SystemExit(0)\n",
                    1,
                ),
                encoding="utf-8",
            )

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(root / "frontier"),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertEqual(result.stdout, "")
            self.assertIn(
                "drivers/ata.cc did not publish an object",
                result.stderr,
            )
            self.assertFalse((root / "frontier").exists())

    def test_source_drift_stops_without_publishing_a_partial_frontier(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES + list(BOUNDARY_DIAGNOSTICS):
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    'shutil.copyfile(root / "fixture.o", destination)\n',
                    (
                        'shutil.copyfile(root / "fixture.o", destination)\n'
                        '(root / "kernel/crypto/aes.cc").write_text('
                        '"int changed;\\n", encoding="utf-8")\n'
                    ),
                    1,
                ),
                encoding="utf-8",
            )
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel CupidC inputs changed during frontier run: "
                "kernel/crypto/aes.cc",
                result.stderr,
            )
            self.assertFalse(output.exists())

    def test_port_io_header_drift_stops_without_publication(self):
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            for source in KERNEL_SOURCES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("int source_fixture;\n", encoding="utf-8")
            header = root / "kernel" / "core" / "ports.h"
            header.write_text("int ports_fixture;\n", encoding="utf-8")
            (root / "fixture.o").write_bytes(_valid_elf32_object())
            compiler = root / "fake_cupidc.py"
            _write_fake_compiler(compiler)
            compiler.write_text(
                compiler.read_text(encoding="utf-8").replace(
                    'shutil.copyfile(root / "fixture.o", destination)\n',
                    (
                        'shutil.copyfile(root / "fixture.o", destination)\n'
                        '(root / "kernel/core/ports.h").write_text('
                        '"int changed;\\n", encoding="utf-8")\n'
                    ),
                    1,
                ),
                encoding="utf-8",
            )
            output = root / "frontier"

            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--compiler",
                    str(compiler),
                    "--runner",
                    sys.executable,
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
            )

            self.assertEqual(result.returncode, 1)
            self.assertIn(
                "kernel CupidC inputs changed during frontier run: "
                "kernel/core/ports.h",
                result.stderr,
            )
            self.assertFalse(output.exists())


class RealKernelCupidCFrontierTests(unittest.TestCase):
    def test_checked_seed_compiles_the_complete_approved_cohort(self):
        if not SEED_MANIFEST.is_file():
            self.skipTest("checked seed manifest is not present")
        seed = SEED_MANIFEST.parent / ("cupidc.exe" if os.name == "nt" else "cupidc.elf")
        if os.name != "nt" and not os.access(seed, os.X_OK):
            self.skipTest("checked seed is not executable")

        root = guest_project_root(REPO_ROOT)
        with tempfile.TemporaryDirectory(
            prefix=".kernel-cupidc-frontier-test-",
            dir=root,
        ) as temporary:
            output = Path(temporary) / "result"
            result = subprocess.run(
                [
                    sys.executable,
                    str(FRONTIER_TOOL),
                    "--root",
                    str(root),
                    "--output-dir",
                    str(output),
                ],
                cwd=REPO_ROOT,
                text=True,
                capture_output=True,
                timeout=FRONTIER_TIMEOUT_SECONDS,
            )

            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(
                result.stdout,
                "kernel CupidC frontier: ok "
                f"({len(KERNEL_SOURCES)} sources, 0 boundaries)\n",
            )
            manifest = json.loads(
                (output / "manifest.json").read_text(encoding="utf-8")
            )
            self.assertEqual(
                [entry["source"] for entry in manifest["sources"]],
                KERNEL_SOURCES,
            )
            self.assertEqual(manifest["boundaries"], [])
            self.assertEqual(
                sum(entry["size"] for entry in manifest["sources"]),
                4105204,
            )
            object_records = {
                entry["source"]: (entry["size"], entry["object_sha256"])
                for entry in manifest["sources"]
            }
            self.assertEqual(
                object_records["kernel/smp/acpi.cc"],
                (
                    5216,
                    '4a03119180c1333c14502499ab565d67565c21ddb4f314967c43c8716117e6b5',
                ),
            )
            self.assertEqual(
                object_records["kernel/smp/mp_tables.cc"],
                (
                    3852,
                    '59e1f997799012395bcb7fb00949b11d795aadc42062ca48491eb13593ba6cfb',
                ),
            )
            self.assertEqual(
                object_records["kernel/smp/percpu.cc"],
                (
                    6632,
                    '05759217404210785bde80b6939342ba5c4491aaa0e0f6fec8949eed8121132a',
                ),
            )
            self.assertEqual(
                object_records["kernel/smp/smp.cc"],
                (
                    9228,
                    '32a1f46227f4ee70ff083461fcac8df9b70224a2851ce8f77a89cac7712c1248',
                ),
            )
            self.assertEqual(
                object_records["drivers/e1000.cc"],
                (
                    7784,
                    'ad6c8a45854b34457d48d61244d35e66e1d2b261b6d6d9d6da5547800c0497da',
                ),
            )
            self.assertEqual(
                object_records["kernel/gui/desktop.cc"],
                (
                    63824,
                    'b4c72deb25bac63a30b05b7c06ea9cb2f411198ce00b02310707fb08107847de',
                ),
            )
            self.assertEqual(
                object_records["kernel/network/socket.cc"],
                (
                    11408,
                    'd8e19361528774903cb4da97006c8fb495d1c7eb266ee995cbb651e6fbf8c764',
                ),
            )
            self.assertEqual(
                object_records["kernel/network/tcp.cc"],
                (
                    18332,
                    '15bbc637e1ac20000a1a9fc82136edc391cefd35d7d1a0da077972eccc934910',
                ),
            )
            self.assertEqual(
                object_records["toolchain/x86.cc"],
                (
                    134256,
                    'c2d0ceada389e5755657db449d1888c44eef46726feb69cc447eaa89e6e21a3e',
                ),
            )
            self.assertEqual(
                object_records["kernel/lang/exec.cc"],
                (
                    19904,
                    'c2d1fb20f44ab4ced33af42c3cc12b9942b15ac287d54e513042660f801baaec',
                ),
            )
            self.assertEqual(
                object_records["toolchain/cupidasm.cc"],
                (
                    168892,
                    'c6a46b03efd04c02427f744d2e477f0d1973fc88a6504ef4e135b8d50d60dab6',
                ),
            )
            port_io_object_records = {
                "drivers/ata.cc": (
                                      10116,
                                      '853db001acc3acf3a19457100e4cc243d0f74a3304ed946ed98f4a1c36002aa2',
                                  ),
                "drivers/keyboard.cc": (
                    11544,
                    '762897d47e0bb8023c9ac5e82edaf90b564ea4864ed314bec39235703536562f',
                ),
                "drivers/mouse.cc": (
                                        14372,
                                        'efca0b8bcc27f7b8e97b86e0eeef3df47fc1d81f7048ba63f16aa87a342e77b2',
                                    ),
                "drivers/pci.cc": (
                                      6844,
                                      'ec40c0bd3da51b0eed7812a91564f4d642a0c959639e0f589c93967cddedea66',
                                  ),
                "drivers/pit.cc": (
                                      2672,
                                      '188303039cb046fd2f15e4b8f0732b0dad55e62c953283f3655916cb6d8186a0',
                                  ),
                "drivers/rtc.cc": (
                                      7156,
                                      'e0a808713e9bc1a67958b71fcad47f54ca6852103e28617220c5ee009a45d73b',
                                  ),
                "drivers/rtl8139.cc": (
                                          7536,
                                          'd4fc6cb88d4185ab3673aba8a58a8eb3b8dd752931216f12f9de6743ca8a8380',
                                      ),
                "drivers/speaker.cc": (
                                          1460,
                                          'd770f50c3ab40a10cf62130496a941b3f0ab4232b5d3aaca2fcddfc88bd0dac3',
                                      ),
                "drivers/vga.cc": (
                                      4808,
                                      'b6943064f79756dcc26697a4a61dc982a39b716c6963327084568ae736d0f38e',
                                  ),
                "kernel/audio/ac97.cc": (
                                            13268,
                                            'c695c4816d91f9030185c025e1ff3108aec8e3c295834044cd71a2919dd13d7b',
                                        ),
                "kernel/core/syscall.cc": (
                                              12388,
                                              '98de7cbcb07a293caeb431624834e092280035d27380a1235576419906e7772a',
                                          ),
                "kernel/lang/shell.cc": (
                                            59268,
                                            'b6bbe36afdf49a8ab1fe0872072fcc6c3e16166bee80e0b17bc487ebcb304090',
                                        ),
                "kernel/usb/ehci.cc": (
                                          20896,
                                          'b44feee5606be0d799edb06cf42027e80d387d07cada8a9a1643162c4ab697e6',
                                      ),
                "kernel/usb/uhci.cc": (
                                          16884,
                                          '040d1fd79f2357fd2fd8c87603d4fb0b19fb2032093c790b838db29331359852',
                                      ),
            }
            self.assertEqual(
                {
                    source: object_records[source]
                    for source in PORT_IO_SOURCES
                },
                port_io_object_records,
            )
            self.assertEqual(
                object_records["kernel/gfx/graphics.cc"],
                (
                    61648,
                    '82d62a85521e32cac6cc8fd450c71f9fb51479e9196132151db72241f9121d7c',
                ),
            )
            self.assertEqual(
                object_records["kernel/lang/cupidc_elf.cc"],
                (
                    40920,
                    'fad98ef966534ce348e7e2452dfd2538ff4c606373cbc70a721f46437b71e3f9',
                ),
            )
            source_driven_object_records = {
                "drivers/serial.cc": (
                                         20064,
                                         '64abd9fa1b26f1f836b0ad001cd657c39ab15cf3c8ca956b02ba8296faeb6c95',
                                     ),
                "drivers/timer.cc": (
                                        6060,
                                        'fb936ce9ef5991ed7774fec2abf4fe812f1f6e6e762e8e98271a584ebdfe5003',
                                    ),
                "kernel/audio/nuked_opl3.cc": (
                                                  39616,
                                                  '4df50681993db5c748e4bb9579915504ca4cfcf60a6f166c82963721283eef56',
                                              ),
                "kernel/core/app_launch.cc": (
                                                 5088,
                                                 '3aa8cd5aaae870bcedf3109ed6c38ff14a6ad03078b3a320e2e4b0589c0d7c56',
                                             ),
                "kernel/core/kernel.cc": (
                                             26508,
                                             'b6f300f9fbddf7fc13b29f635c358893d6b3e6cb7ee512ac07ae173f2bf34fc1',
                                         ),
                "kernel/core/panic.cc": (
                                            9540,
                                            '5a2f1698e6628c562a2317cfc3cd0bdb7e16206a8c2a0fc7d6eaf17bbc582b25',
                                        ),
                "kernel/core/process.cc": (
                                              34476,
                                              '63f9b2ba23648947373124806b9663a94b05d5324cc87f7b7ccad77c95116958',
                                          ),
                "kernel/core/string.cc": (
                                             13820,
                                             "b748de8c4a5f1f5ab4a15c567686d989"
                                             "86bf62ad6014eba8c703d5053f579a7d",
                                         ),
                "kernel/cpu/fpu.cc": (
                                         6384,
                                         'e76925f1d642da557333a55f528ada2842d814abe94db1a94973bbdca8b2a091',
                                     ),
                "kernel/cpu/idt.cc": (
                                         8584,
                                         '485dd1f3169b36da6ef9b69a4b83a9de96723a1fc1176c892002b3d5bbe48540',
                                     ),
                "kernel/cpu/irq.cc": (
                                         3972,
                                         '8e67cb35f182413088f7b9461932ecfb0934f5e618590e49dda356310bf107fd',
                                     ),
                "kernel/cpu/ksyms.cc": (
                                           2348,
                                           '83b5dfdd3ac008c26450415b87d654e2f19f7594ff0e2651d1f7fe45ff9afb97',
                                       ),
                "kernel/cpu/libm.cc": (
                                          16004,
                                          "91cb378447c48e9aac0d94ea858257b2"
                                          "d5c44540ea77a78ed8abfb1ae83bcf36",
                                      ),
                "kernel/cpu/pic.cc": (
                                         2048,
                                         'b04ad2fca2922212f52dadb77ac3fd84229f51bcbef8c3c91f22449992bcde5a',
                                     ),
                "kernel/cpu/simd.cc": (
                                          8008,
                                          "7f63adc1b925f8cf8e0f8c3e202a1a5b"
                                          "e0bbd53fc378e086a849da3495870378",
                                      ),
                "kernel/fs/fat16.cc": (
                                          54940,
                                          'ddf2d377512ac7dfac5aa4b8e775cc6140bdfc27f796510f737b6e9e30d9e103',
                                      ),
                "kernel/fs/iso9660.cc": (
                                            12220,
                                            '2ed3389343f9895ccc7dd4b425438ccf1a03329fa64236a4f15602ac85752f7b',
                                        ),
                "kernel/fs/loopdev.cc": (
                                            3116,
                                            '896b3464adc765cef2d52f6d1981bff1c8032b51c4a88e2187afdbc0dca120de',
                                        ),
                "kernel/gfx/deflate.cc": (
                                             9584,
                                             '5c28b81907ff87c3de6d743bffb3f6fd97904351d65c836f032be788696fc688',
                                         ),
                "kernel/gfx/gfx2d.cc": (
                                           59164,
                                           'b8dee1948a2d7fa628cade893fd7619531c75824738526d43b3e013a0d52ae19',
                                       ),
                "kernel/gfx/glyph_raster.cc": (
                                                  10456,
                                                  '91e5c7f9fa14691e97476be1f63d0dc75b3a6082246eae8749cdb5f7d4fbcda7',
                                              ),
                "kernel/gfx/jpeg.cc": (
                                          19164,
                                          '269fd9e02674f26e00978e01d774e7a8bfda77a80b3ca94be7dc6db9197ea596',
                                      ),
                "kernel/gfx/png.cc": (
                                         21516,
                                         '38628465c8b73dc2cb185d7be6c4227db8e310f403b1ff5b9862cbb93481e4ec',
                                     ),
                "kernel/gui/ed.cc": (
                                        51008,
                                        '939ce4cad259d74b3bc0241db8ab66440ab7633777e8caa1fbccd03745411b9b',
                                    ),
                "kernel/lang/as.cc": (
                                         141172,
                                         '6013c5c6efeead97fc7766bb201b1ac60ed6f92b5879576f88167a881f6f277d',
                                     ),
                "kernel/lang/cupidc.cc": (
                    23472,
                    '8d0d1fe49285eadb8e3bd268fffad14a75b4f10feaaa24d0ff630711091a0849',
                ),
                "kernel/lang/cupidc_bindings.cc": (
                    103852,
                    'eeaa76f8b4b0d5b38ba81236048c618cffabd62f5769e2f715cea6b7fb6123c4',
                ),
                "kernel/lang/cupidc_desktop.cc": (
                    100372,
                    '65714409727b5339c9998ca5da695c10795a4f8b6c7b272941ba087a969d40a9',
                ),
                "kernel/lang/cupidc_lex.cc": (
                                                 72472,
                                                 '8e285e4c2712c0e25b08828eee0a078d4bed9fad9b399edda44e61b913fa45a7',
                                             ),
                "kernel/lang/cupidc_assignment.cc": (
                    55396,
                    '5da82fa5d7bd81b76f09724a8283b62db6087c7dbd3d0a2ecc467bd733935039',
                ),
                "kernel/lang/cupidc_callbacks.cc": (
                    43288,
                    'b9b571f1bbb528dc5290d7a9fdde325abc7ba2dace5dd9e4e35d7549c6bdfe49',
                ),
                "kernel/lang/cupidc_calls.cc": (
                    32272,
                    '2e16ea829caed838244282bc3449f2bb0695d57fa036eccf900b05c7fd228dca',
                ),
                "kernel/lang/cupidc_constants.cc": (
                    29952,
                    'd86daa4e0e2008e6a2e7d6e89431ba26ed3bbb073c1895af04927520b0f26073',
                ),
                "kernel/lang/cupidc_declarations.cc": (
                    28016,
                    'ba7c4b60b548dd546968c98ffe49c698e19b9992897f25185581df6058464a90',
                ),
                "kernel/lang/cupidc_expressions.cc": (
                    32780,
                    '92a0b3ff70afd80659269fa4511895e5969a29b79e66c1c254faca3d955d0bf0',
                ),
                "kernel/lang/cupidc_functions.cc": (
                    22724,
                    '859d4e57761f8d98dc8f958c389f35f40a5abe9c7db368cf99d3aa5e4a69315b',
                ),
                "kernel/lang/cupidc_inline_asm.cc": (
                    23720,
                    '2f8dcc332ea7ff407caf6ec11ae6f435fb1ea21d8b9746d5fcd842fd53a4882e',
                ),
                "kernel/lang/cupidc_machine.cc": (
                    17604,
                    '927b84b06e45b0618a8b2caa66a4ee27ec28fe15338013d1fd1a1fa94165c503',
                ),
                "kernel/lang/cupidc_parse.cc": (
                    37108,
                    '0023654b9966f5d4442be8d38f97166fed06d9919d6d4a453344ea784912f380',
                ),
                "kernel/lang/cupidc_primary.cc": (
                    42144,
                    '5b0a8de94e077533dbd651f88f9ae45b899dab076bebbbf3c2454182123bf9c8',
                ),
                "kernel/lang/cupidc_statements.cc": (
                    31048,
                    '2f89b40ba2b36d53f4f634e8a008e4c00a67654926fa2ad2dd6984252159d9c0',
                ),
                "kernel/lang/cupidc_symbols.cc": (
                    18344,
                    '8c007e5e30009338360ddb334fa0ba5f11471ec82ec91b598e8feec69d4dd32d',
                ),
                "kernel/lang/cupidc_tokens.cc": (
                    6348,
                    '5bd9acccc4d777749d7f359330772d0e59ab874bb727e422547738b5d6d552e9',
                ),
                "kernel/lang/cupidc_types.cc": (
                    32732,
                    'dbea96b999fee7bfea68fde7accc26f421fc8eedd415f6e7b5e1711fc4253852',
                ),
                "kernel/lang/cupidc_string.cc": (
                                                    6736,
                                                    '3e77b73a5a73431804301a63a406a83111897d8edbe5022680681c09e9553fce',
                                                ),
                "kernel/lang/shell_builtins.cc": (
                    60064,
                    'cbf88efa8f60f357a87ab8705515f6d3517336429848f67913c0da53e2a30de7',
                ),
                "kernel/lang/shell_dispatch.cc": (
                    39088,
                    'a75fa4c84573aed409d8ac6747bba66af16c304cec412c1f6fa2bead9429eedd',
                ),
                "kernel/lang/ssh_io.cc": (
                                             11280,
                                             'f1963cbbf25e96466335e13ccefdcc8f70d072aa6c4f542bfcc2d64aba998225',
                                         ),
                "kernel/mm/memory.cc": (
                                           17020,
                                           'cfaa21985f11b0d2e8862043a88ea8bcc7b0a9d5b976647acd5c51a24386f0ff',
                                       ),
                "kernel/mm/paging.cc": (
                                           2160,
                                           'd05ed260c64d8f20da804d23157825405e25f4276289f7068d244a1d1bfab914',
                                       ),
                "kernel/network/sshd.cc": (
                                              44512,
                                              'd9178da6446f4ef06263d811a02335e7cdd490c606091bb2641296f40df86916',
                                          ),
                "kernel/network/udp.cc": (
                                             2940,
                                             'cd9f3725faabca73732a22b2b358ada3bd1ce9991af0641306e3e7001af2abd6',
                                         ),
                "kernel/smp/bkl.cc": (
                                         3016,
                                         '577e3166bf3d19a3d1a104a7259e81a4313e40d085485da4fea3fabb68d8025d',
                                     ),
                "kernel/smp/lapic.cc": (
                                           3764,
                                           'f82ecdbc663452101a2c9c79f7d36bb325443013462e0b7f476b1fb321b12c24',
                                       ),
                "kernel/tls/tls_ca_bundle.cc": (
                    388,
                    'f94fe7c44ba8fbb94df7ef97f8e37c6ddb0155eba143c07d154803a2c9171ec2',
                ),
            }
            self.assertEqual(
                {
                    source: object_records[source]
                    for source in SOURCE_DRIVEN_SOURCES
                },
                source_driven_object_records,
            )
            self.assertIn(
                "kernel/doom/dglibc_selftest.inc",
                manifest["input_snapshot"]["files"],
            )
            self.assertIn(
                "toolchain/tests/cupidc_source_spelling_fixture.h",
                manifest["input_snapshot"]["files"],
            )
            self.assertEqual(
                (manifest["input_snapshot"]["count"], manifest["input_snapshot"]["sha256"]),
                FRONTIER_INPUT_FINGERPRINT,
            )
            self.assertEqual(
                manifest["provenance"]["compiler"],
                {
                    "mode": "checked-seed",
                    "sha256": hashlib.sha256(seed.read_bytes()).hexdigest(),
                    "size": seed.stat().st_size,
                    "seed_manifest_sha256": hashlib.sha256(
                        SEED_MANIFEST.read_bytes()
                    ).hexdigest(),
                },
            )


if __name__ == "__main__":
    unittest.main()
