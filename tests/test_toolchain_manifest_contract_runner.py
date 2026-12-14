## @file
#  @brief Verify guarded execution of the toolchain manifest contract.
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

from tests.toolchain_manifest_fixtures import (
    _build_contract,
    _disk_context_fixture,
    _owner_context_fixture,
    _seed_context_bytes,
    _seed_fixture,
)
from tools import bootstrap_toolchain, toolchain_manifest_contract


REPO_ROOT = Path(__file__).resolve().parents[1]
REAL_CAPTURE_LIVE_CLOSURE = (
    toolchain_manifest_contract._capture_live_manifest_closure
)
REAL_REQUIRE_LIVE_MEMBERSHIP = (
    toolchain_manifest_contract._require_live_closure_membership
)
REAL_VERIFY_PUBLICATION_INPUTS = (
    toolchain_manifest_contract.cupidc_toolchain_contracts
    .verify_publication_inputs
)

EXPECTED_BUILD_INPUTS = (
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


def _write_publication_at(output: Path):
    output.mkdir(parents=True)
    manifest, observations, _seed, _facts = _owner_context_fixture()
    for name, _kind, _size, _digest in observations:
        (output / name).write_bytes(f"checked:{name}\n".encode("ascii"))
    (output / "manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="ascii",
    )
    return output, manifest, observations


SDK_LINK_WORKER_INPUT = "toolchain/hosted/sdk_stage_link.cc"


def _write_publication(root: Path):
    return _write_publication_at(root / "toolchain/build/cupidc-contracts")


def _rewrite_with_live_closure(
    output: Path, manifest, *, windows_user_link_aliases=False, windows_long_paths=False,
    include_sdk_verifier=False, include_sdk_link_worker=False, split=True,
):
    root = REPO_ROOT.resolve()
    contract_inputs = (
        toolchain_manifest_contract.cupidc_toolchain_contracts
        ._contract_input_paths(root)
    )
    manifest["inputs"] = (
        toolchain_manifest_contract.cupidc_toolchain_contracts
        ._snapshot_contract_inputs(root, contract_inputs)
    )
    manifest["inputs"].pop(SDK_LINK_WORKER_INPUT, None)
    if include_sdk_link_worker:
        manifest["inputs"].update(
            toolchain_manifest_contract.cupidc_toolchain_contracts
            ._snapshot_contract_inputs(root, (root / SDK_LINK_WORKER_INPUT,))
        )
    sdk = toolchain_manifest_contract.cupidc_toolchain_contracts
    if split:
        for name, source in sdk.CONTRACT_MODULES.items():
            manifest["object_comparisons"][name] = manifest["inputs"][source]
    else:
        for source in (*sdk.CONTRACT_MODULES.values(), *sdk.CONTRACT_MODULE_HEADERS):
            del manifest["inputs"][source]
        for name in sdk.CONTRACT_MODULES:
            manifest["object_comparisons"].pop(name, None)
    manifest["input_count"] = len(manifest["inputs"])
    seed_path = root / "bootstrap/seeds/i386-linux/manifest.json"
    seed = bootstrap_toolchain.verify_seed_inputs(seed_path)
    manifest["bootstrap"]["seed_manifest"] = {
        "path": seed_path.relative_to(root).as_posix(),
        "sha256": seed.manifest_sha256,
    }
    plan = bootstrap_toolchain._candidate_build_plan(
        seed.manifest["build_plan"], include_sdk_verifier=include_sdk_verifier)
    manifest["bootstrap"]["build_plan_sha256"] = bootstrap_toolchain._build_plan_sha256(plan)
    manifest["tool_fixed_point"]["c_objects"] = len(plan["sources"])
    source_files = (
        toolchain_manifest_contract.cupidc_toolchain_contracts
        .capture_source_snapshot(
            root, plan, windows_utf8=True, windows_long_paths=windows_long_paths,
            windows_user_link_aliases=windows_user_link_aliases, windows_observer_workers=True
        )
    )
    manifest["bootstrap"]["source_inputs"] = {
        "count": len(source_files),
        "files": source_files,
        "sha256": (
            toolchain_manifest_contract.cupidc_toolchain_contracts
            ._snapshot_sha256(source_files)
        ),
    }
    (output / "manifest.json").write_text(
        json.dumps(manifest, indent=2, sort_keys=True) + "\n",
        encoding="ascii",
    )


def _expected_report():
    return {
        "artifact_count": 22,
        "artifact_total_bytes": 682,
        "bootstrap_source_input_count": 112,
        "input_count": 112,
        "schema": "cupid.toolchain-manifest-verification.v1",
    }


def _decode_request(request: bytes):
    if request[:8] != b"CUPMAN6\0":
        raise AssertionError("request magic differs")
    offset = 8

    def take_u32():
        nonlocal offset
        value = struct.unpack_from("<I", request, offset)[0]
        offset += 4
        return value

    def take_u64():
        nonlocal offset
        value = struct.unpack_from("<Q", request, offset)[0]
        offset += 8
        return value

    def take_bytes():
        nonlocal offset
        size = take_u32()
        value = request[offset : offset + size]
        offset += size
        return value

    seed_context = {
        "manifest_sha256": take_bytes().decode("ascii"),
        "build_plan_sha256": take_bytes().decode("ascii"),
        "artifacts": tuple(
            (take_bytes().decode("ascii"), take_u64(), take_bytes().decode("ascii"))
            for _ in range(take_u32())
        ),
    }
    manifest = take_bytes()
    def take_observations():
        observations = []
        for _ in range(take_u32()):
            observations.append(
                (
                    take_bytes().decode("ascii"),
                    take_u32(),
                    take_u64(),
                    take_bytes().decode("ascii"),
                )
            )
        return observations

    artifact_observations = take_observations()
    input_observations = take_observations()
    bootstrap_observations = take_observations()
    seed_path = take_bytes().decode("ascii")
    seed_bytes = take_bytes()
    seed_observations = take_observations()
    if offset != len(request):
        raise AssertionError("request has trailing bytes")
    return {
        "artifact_observations": artifact_observations,
        "bootstrap_observations": bootstrap_observations,
        "input_observations": input_observations,
        "manifest": manifest,
        "seed_bytes": seed_bytes,
        "seed_observations": seed_observations,
        "seed_path": seed_path,
        "seed_context": seed_context,
    }


def _fixture_closure(_reader, _root, report):
    input_observations = tuple(
        (path, 1, record["size"], record["sha256"])
        for path, record in sorted(report["inputs"].items())
    )
    source_files = report["bootstrap"]["source_inputs"]["files"]
    bootstrap_observations = tuple(
        (path, 1, record["size"], record["sha256"])
        for path, record in sorted(source_files.items())
    )
    seed_bytes, seed_observations = _seed_fixture(report)
    return (
        input_observations,
        bootstrap_observations,
        report["bootstrap"]["seed_manifest"]["path"],
        seed_bytes,
        tuple(seed_observations),
        (),
    )


class ToolchainManifestContractRunnerTests(unittest.TestCase):
    def setUp(self):
        self.verify_inputs_patch = mock.patch.object(
            toolchain_manifest_contract.cupidc_toolchain_contracts,
            "verify_publication_inputs",
        )
        self.verify_inputs = self.verify_inputs_patch.start()
        self.addCleanup(self.verify_inputs_patch.stop)
        self.capture_closure_patch = mock.patch.object(
            toolchain_manifest_contract,
            "_capture_live_manifest_closure",
            side_effect=_fixture_closure,
        )
        self.capture_closure = self.capture_closure_patch.start()
        self.addCleanup(self.capture_closure_patch.stop)
        # Unit fixtures omit executable bytes; real cohort validation is exercised
        # by the checked-seed integration tests and the adapter boundary tests.
        self.seed_context_patch = mock.patch.object(
            toolchain_manifest_contract.cupidc_toolchain_contracts,
            "_manifest_seed_context_from_captured",
            side_effect=lambda manifest, _artifacts: _seed_context_bytes(manifest),
        )
        self.seed_context_patch.start()
        self.addCleanup(self.seed_context_patch.stop)
        self.membership_patch = mock.patch.object(
            toolchain_manifest_contract,
            "_require_live_closure_membership",
        )
        self.membership = self.membership_patch.start()
        self.addCleanup(self.membership_patch.stop)

    def test_linked_publication_is_rejected_before_directory_traversal(self):
        reader = mock.Mock()
        reader.directory_snapshot.side_effect = (
            toolchain_manifest_contract.artifact_size_policy.SizePolicyError(
                "path component is linked or reparse"
            )
        )
        with self.assertRaisesRegex(
            toolchain_manifest_contract.ToolchainManifestContractError,
            "cannot inspect Toolchain publication",
        ):
            toolchain_manifest_contract._capture_request(
                reader,
                "toolchain/build/cupidc-contracts",
            )
        reader.capture.assert_not_called()

    def test_contract_build_input_closure_is_exact(self):
        self.assertEqual(
            toolchain_manifest_contract.BUILD_INPUTS,
            EXPECTED_BUILD_INPUTS,
        )

    def test_make_shaped_paths_are_resolved_from_the_repository_root(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            output_logical, output = (
                toolchain_manifest_contract._resolve_repository_path(
                    root,
                    Path("toolchain/build/cupidc-contracts"),
                    "Toolchain publication",
                )
            )
            seed_logical, seed = (
                toolchain_manifest_contract._resolve_repository_path(
                    root,
                    Path("bootstrap/seeds/i386-windows/manifest.json"),
                    "execution seed manifest",
                )
            )
        self.assertEqual(
            output_logical, "toolchain/build/cupidc-contracts"
        )
        self.assertEqual(
            output, root / "toolchain/build/cupidc-contracts"
        )
        self.assertEqual(
            seed_logical, "bootstrap/seeds/i386-windows/manifest.json"
        )
        self.assertEqual(
            seed, root / "bootstrap/seeds/i386-windows/manifest.json"
        )

    def test_make_shaped_cli_ignores_a_conflicting_tools_package(self):
        with tempfile.TemporaryDirectory() as directory:
            shadow_root = Path(directory)
            shadow_tools = shadow_root / "tools"
            shadow_tools.mkdir()
            (shadow_tools / "__init__.py").write_text(
                'raise RuntimeError("shadow tools package imported")\n',
                encoding="ascii",
            )
            environment = os.environ.copy()
            environment["PYTHONPATH"] = str(shadow_root)
            result = subprocess.run(
                [
                    sys.executable,
                    str(REPO_ROOT / "tools/toolchain_manifest_contract.py"),
                    "--help",
                ],
                cwd=REPO_ROOT / "toolchain",
                env=environment,
                capture_output=True,
                text=True,
                check=False,
            )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("verify", result.stdout)
        self.assertNotIn("shadow tools package imported", result.stderr)
        self.assertNotIn("Traceback", result.stderr)

    def test_same_metadata_trust_input_rewrite_is_rejected(self):
        reader = mock.Mock()
        capture = mock.Mock()
        capture.payload = b"changed"
        reader.capture.return_value = (capture, None)
        with self.assertRaisesRegex(
            toolchain_manifest_contract.ToolchainManifestContractError,
            "trust input changed",
        ):
            toolchain_manifest_contract._require_payloads_unchanged(
                reader,
                (("tools/toolchain_manifest_contract.py", b"original"),),
                "contract trust input",
            )

    def test_execution_seed_rejects_an_unlisted_tool_image(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            seed = root / "bootstrap/seeds/i386-windows"
            seed.mkdir(parents=True)
            files = tuple(
                f"{name}.exe"
                for name in (
                    "cupidasm",
                    "cupidc",
                    "cupiddis",
                    "cupidld",
                    "cupidobj",
                    "cupidbuild",
                )
            )
            for name in (*files, "rogue.exe"):
                (seed / name).write_bytes(b"image")
            with self.assertRaisesRegex(
                toolchain_manifest_contract.ToolchainManifestContractError,
                "artifact membership differs",
            ):
                with toolchain_manifest_contract.artifact_size_policy._PinnedRepository(
                    root
                ) as reader:
                    toolchain_manifest_contract._seed_directory_membership(
                        reader,
                        "bootstrap/seeds/i386-windows/manifest.json",
                        "exe",
                        files,
                    )

    def test_execution_seed_parent_link_is_rejected_by_the_pinned_reader(self):
        with tempfile.TemporaryDirectory() as root_directory:
            with tempfile.TemporaryDirectory() as outside_directory:
                root = Path(root_directory)
                outside = Path(outside_directory)
                source = outside / "seed"
                source.mkdir()
                (source / "manifest.json").write_text(
                    "{}\n", encoding="ascii"
                )
                alias = root / "seed-link"
                try:
                    alias.symlink_to(source, target_is_directory=True)
                except OSError as error:
                    self.skipTest(
                        f"directory links are unavailable: {error}"
                    )
                with toolchain_manifest_contract.artifact_size_policy._PinnedRepository(
                    root
                ) as reader:
                    with self.assertRaises(
                        toolchain_manifest_contract.artifact_size_policy.SizePolicyError
                    ):
                        toolchain_manifest_contract.artifact_size_policy._required_capture(
                            reader,
                            "seed-link/manifest.json",
                            "execution seed manifest",
                        )

    def test_final_membership_rechecks_captured_windows_profiles(self):
        seed_bytes = (
            REPO_ROOT / "bootstrap/seeds/i386-linux/manifest.json"
        ).read_bytes()
        resolver = "toolchain/hosted/i386-windows/utf8_long_path_start.asm"
        generation_clock = "toolchain/hosted/i386-windows/generation_clock.asm"
        inputs = (("toolchain/ctool.h", 1, 1, "0" * 64),)
        profiles = ((False, False, False), (False, True, False), (True, False, False),
                    (True, True, False), (True, True, True))
        for long_paths, aliases, scheduler in profiles:
            expected = ("toolchain/ctool.cc",) + ((resolver,) if long_paths else ()) + (
                ("toolchain/hosted/i386-windows/final_path_start.asm",) if aliases else ()) + (
                (generation_clock,) if scheduler else ())
            expected = tuple(sorted(expected))
            observations = tuple((name, 1, 1, "0" * 64) for name in expected)
            current = expected

            def recapture(_reader, _plan, *, windows_long_paths=False, windows_user_link_aliases=False,
                          windows_observer_workers=False, windows_generation_scheduler=False):
                self.assertEqual(windows_long_paths, long_paths)
                self.assertEqual(windows_user_link_aliases, aliases)
                self.assertTrue(windows_observer_workers)
                self.assertEqual(windows_generation_scheduler, scheduler)
                return current

            with self.subTest(long_paths=long_paths, aliases=aliases, scheduler=scheduler), mock.patch.object(
                toolchain_manifest_contract, "_contract_input_logical_paths",
                return_value=("toolchain/ctool.h",),
            ), mock.patch.object(
                toolchain_manifest_contract, "_bootstrap_input_logical_paths",
                side_effect=recapture,
            ):
                REAL_REQUIRE_LIVE_MEMBERSHIP(
                    mock.sentinel.reader, inputs, observations, seed_bytes
                )
                for changed in (expected + ("toolchain/new.h",), expected[1:]):
                    current = changed
                    with self.assertRaisesRegex(
                        toolchain_manifest_contract.ToolchainManifestContractError,
                        "input membership changed",
                    ):
                        REAL_REQUIRE_LIVE_MEMBERSHIP(
                            mock.sentinel.reader, inputs, observations, seed_bytes
                        )
                current = expected
                REAL_REQUIRE_LIVE_MEMBERSHIP(
                    mock.sentinel.reader, inputs, observations, seed_bytes
                )

    def test_final_membership_check_rejects_a_new_contract_input(self):
        seed_manifest = bootstrap_toolchain.verify_seed_inputs(
            REPO_ROOT / "bootstrap/seeds/i386-linux/manifest.json"
        ).manifest
        seed_bytes = (
            REPO_ROOT / "bootstrap/seeds/i386-linux/manifest.json"
        ).read_bytes()
        bootstrap_paths = tuple(
            bootstrap_toolchain._source_input_paths(
                REPO_ROOT, seed_manifest["build_plan"]
            )
        )
        input_observations = (("toolchain/ctool.h", 1, 1, "0" * 64),)
        bootstrap_observations = tuple(
            (path, 1, 1, "0" * 64) for path in bootstrap_paths
        )
        with mock.patch.object(
            toolchain_manifest_contract,
            "_contract_input_logical_paths",
            return_value=(
                "toolchain/ctool.h",
                "toolchain/new-contract-input.h",
            ),
        ):
            with mock.patch.object(
                toolchain_manifest_contract,
                "_bootstrap_input_logical_paths",
                return_value=bootstrap_paths,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "input membership changed",
                ):
                    REAL_REQUIRE_LIVE_MEMBERSHIP(
                        mock.sentinel.reader,
                        input_observations,
                        bootstrap_observations,
                        seed_bytes,
                    )

    def test_verify_binds_one_pinned_manifest_and_artifact_snapshot(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, manifest, observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            captured = {}

            def run_contract(
                _reader, _root, selected_manifest, request, timeout
            ):
                captured["execution_manifest"] = selected_manifest
                captured["request"] = request
                captured["timeout"] = timeout
                return _expected_report()

            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                side_effect=run_contract,
            ):
                report = toolchain_manifest_contract.verify_with_contract(
                    root,
                    output,
                    execution_manifest,
                    timeout=37,
                )

            decoded = _decode_request(captured["request"])
            self.assertEqual(
                decoded["manifest"], (output / "manifest.json").read_bytes()
            )
            self.assertEqual(
                decoded["artifact_observations"],
                sorted(observations),
            )
            self.assertEqual(len(decoded["input_observations"]), 112)
            self.assertIn(
                "toolchain/x86.cc",
                {
                    path
                    for path, _kind, _size, _digest in decoded[
                        "input_observations"
                    ]
                },
            )
            self.assertEqual(len(decoded["bootstrap_observations"]), 112)
            self.assertEqual(len(decoded["seed_observations"]), 6)
            self.assertEqual(
                decoded["seed_context"]["manifest_sha256"],
                hashlib.sha256(decoded["seed_bytes"]).hexdigest(),
            )
            self.assertEqual(
                decoded["seed_context"]["artifacts"],
                tuple((name, size, digest) for name, _kind, size, digest
                      in decoded["seed_observations"]),
            )
            self.assertEqual(
                decoded["seed_path"],
                manifest["bootstrap"]["seed_manifest"]["path"],
            )
            self.assertEqual(captured["execution_manifest"], "execution.json")
            self.assertEqual(captured["timeout"], 37)
            self.assertEqual(report["artifact_count"], len(manifest["artifacts"]))

    def test_verify_checks_live_publication_inputs_before_and_after_contract(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                return_value=_expected_report(),
            ):
                toolchain_manifest_contract.verify_with_contract(
                    root,
                    output,
                    execution_manifest,
                )
            self.assertEqual(self.verify_inputs.call_count, 2)
            for call in self.verify_inputs.call_args_list:
                self.assertEqual(call.args[0], root.resolve())
                self.assertEqual(
                    call.args[1]["schema"],
                    "cupid.toolchain-contracts.v3",
                )

    def test_second_live_input_check_rejects_drift_after_the_contract(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            self.verify_inputs.side_effect = (
                None,
                toolchain_manifest_contract.cupidc_toolchain_contracts.ContractError(
                    "published contract inputs differ from the live source"
                ),
            )
            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                return_value=_expected_report(),
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "published contract inputs differ",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )
        self.assertEqual(self.verify_inputs.call_count, 2)

    def test_python_oracle_uses_the_same_captured_manifest_as_the_contract(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, manifest_a, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            manifest_b = json.loads(json.dumps(manifest_a))
            first_input = sorted(manifest_a["inputs"])[0]
            manifest_a["inputs"][first_input]["sha256"] = "0" * 64
            manifest_a_bytes = (
                json.dumps(manifest_a, indent=2, sort_keys=True) + "\n"
            ).encode("ascii")
            manifest_b_bytes = (
                json.dumps(manifest_b, indent=2, sort_keys=True) + "\n"
            ).encode("ascii")
            manifest_path = output / "manifest.json"
            manifest_path.write_bytes(manifest_a_bytes)
            manifest_status = manifest_path.stat()
            verify_publication = toolchain_manifest_contract._verify_captured_publication

            def swap_during_oracle(snapshots):
                manifest_path.write_bytes(manifest_b_bytes)
                try:
                    return verify_publication(snapshots)
                finally:
                    manifest_path.write_bytes(manifest_a_bytes)
                    os.utime(
                        manifest_path,
                        ns=(
                            manifest_status.st_atime_ns,
                            manifest_status.st_mtime_ns,
                        ),
                    )

            def reject_manifest_a(_root, report):
                if report["inputs"][first_input]["sha256"] == "0" * 64:
                    raise toolchain_manifest_contract.cupidc_toolchain_contracts.ContractError(
                        "published contract inputs differ from the live source"
                    )

            self.verify_inputs.side_effect = reject_manifest_a
            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                return_value=_expected_report(),
            ):
                with (
                    mock.patch.object(
                        toolchain_manifest_contract,
                        "_verify_captured_publication",
                        side_effect=swap_during_oracle,
                    ),
                    mock.patch.object(
                        tempfile, "TemporaryDirectory",
                        side_effect=AssertionError("publication was staged"),
                    ),
                ):
                    with self.assertRaisesRegex(
                        toolchain_manifest_contract.ToolchainManifestContractError,
                        "published contract inputs differ",
                    ):
                        toolchain_manifest_contract.verify_with_contract(
                            root,
                            output,
                            execution_manifest,
                        )

    def test_captured_oracle_rejects_same_size_artifact_changes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            name, _kind, size, _digest = observations[0]
            (output / name).write_bytes(b"!" * size)
            with mock.patch.object(toolchain_manifest_contract, "_build_and_run_contract") as run:
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "published contract artifact differs",
                ):
                    toolchain_manifest_contract.verify_with_contract(root, output, execution_manifest)
                run.assert_not_called()

    def _check_seed_publication_profile(self, *, aliases=False, long_paths=False, link_worker=False):
        self.seed_context_patch.stop()
        execution_manifest = REPO_ROOT / (
            "bootstrap/seeds/i386-windows/manifest.json"
            if os.name == "nt"
            else "bootstrap/seeds/i386-linux/manifest.json"
        )
        if not execution_manifest.is_file():
            self.skipTest("the checked execution seed is unavailable")
        with tempfile.TemporaryDirectory(
            prefix=".toolchain-manifest-publication-", dir=REPO_ROOT
        ) as directory:
            output, manifest, _observations = _write_publication_at(
                Path(directory) / "publication"
            )
            _rewrite_with_live_closure(
                output, manifest, windows_user_link_aliases=aliases,
                windows_long_paths=long_paths, include_sdk_verifier=link_worker,
                include_sdk_link_worker=link_worker,
            )
            self.assertIn(
                "toolchain/tests/cupidc_source_spelling_fixture.h", manifest["inputs"]
            )
            with mock.patch.object(
                toolchain_manifest_contract,
                "_capture_live_manifest_closure",
                side_effect=REAL_CAPTURE_LIVE_CLOSURE,
            ):
                with mock.patch.object(
                    toolchain_manifest_contract,
                    "_require_live_closure_membership",
                    side_effect=REAL_REQUIRE_LIVE_MEMBERSHIP,
                ):
                    with mock.patch.object(
                        toolchain_manifest_contract.cupidc_toolchain_contracts,
                        "verify_publication_inputs",
                        side_effect=REAL_VERIFY_PUBLICATION_INPUTS,
                    ):
                        report = (
                            toolchain_manifest_contract.verify_with_contract(
                                REPO_ROOT,
                                output,
                                execution_manifest,
                                timeout=120,
                            )
                        )
        expected = _expected_report()
        expected["bootstrap_source_input_count"] = manifest["bootstrap"]["source_inputs"]["count"]
        expected["input_count"] = 169 if link_worker else 168
        self.assertEqual(report, expected)

    def test_checked_seed_build_runs_the_manifest_contract(self):
        self._check_seed_publication_profile()

    def test_checked_seed_verifies_the_current_alias_publication_profile(self):
        self._check_seed_publication_profile(aliases=True)

    def test_checked_seed_verifies_the_current_alias_long_publication_profile(self):
        self._check_seed_publication_profile(aliases=True, long_paths=True)

    def test_checked_seed_verifies_the_sdk_link_worker_publication(self):
        self._check_seed_publication_profile(link_worker=True)

    def test_verify_rejects_a_report_that_differs_from_the_oracle(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            wrong = _expected_report()
            wrong["artifact_count"] = 20
            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                return_value=wrong,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "differs from the independent Python oracle",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )

    def test_verify_rejects_live_artifact_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")

            def change_artifact(
                _reader, _root, _manifest, _request, _timeout
            ):
                (output / observations[0][0]).write_bytes(b"changed\n")
                return _expected_report()

            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                side_effect=change_artifact,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "publication changed while the contract ran",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )

    def test_verify_rejects_same_metadata_artifact_content_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")

            def change_artifact(
                _reader, _root, _manifest, _request, _timeout
            ):
                target = output / observations[0][0]
                status = target.stat()
                original = target.read_bytes()
                target.write_bytes(bytes([original[0] ^ 1]) + original[1:])
                os.utime(
                    target,
                    ns=(status.st_atime_ns, status.st_mtime_ns),
                )
                return _expected_report()

            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                side_effect=change_artifact,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "publication changed while the contract ran",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )

    def test_verify_rejects_publication_membership_drift(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")

            def add_artifact(_reader, _root, _manifest, _request, _timeout):
                (output / "unexpected.elf").write_bytes(b"unexpected\n")
                return _expected_report()

            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                side_effect=add_artifact,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "publication changed while the contract ran",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )

    @unittest.skipIf(os.name == "nt", "POSIX rename semantics are required")
    def test_verify_rejects_repository_root_replaced_by_a_link(self):
        with tempfile.TemporaryDirectory() as directory:
            parent = Path(directory)
            root = parent / "root"
            root.mkdir()
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            moved = parent / "moved-root"

            def replace_root(
                _reader, _root, _manifest, _request, _timeout
            ):
                root.rename(moved)
                root.symlink_to(moved, target_is_directory=True)
                return _expected_report()

            try:
                with mock.patch.object(
                    toolchain_manifest_contract,
                    "_build_and_run_contract",
                    side_effect=replace_root,
                ):
                    with self.assertRaisesRegex(
                        toolchain_manifest_contract.ToolchainManifestContractError,
                        "repository root changed",
                    ):
                        toolchain_manifest_contract.verify_with_contract(
                            root, output, execution_manifest
                        )
            finally:
                if root.is_symlink():
                    root.unlink()
                if moved.exists():
                    moved.rename(root)

    @unittest.skipIf(os.name == "nt", "POSIX rename semantics are required")
    def test_one_pinned_reader_survives_a_repository_swap_back(self):
        with tempfile.TemporaryDirectory() as directory:
            parent = Path(directory)
            root = parent / "root"
            root.mkdir()
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            original_manifest = (output / "manifest.json").read_bytes()
            original_names = tuple(sorted(path.name for path in output.iterdir()))
            moved = parent / "moved-root"

            def swap_root_back(
                reader, _root, _manifest, _request, _timeout
            ):
                root.rename(moved)
                replacement = root / "toolchain/build/cupidc-contracts"
                replacement.mkdir(parents=True)
                replacement_manifest = replacement / "manifest.json"
                replacement_manifest.write_bytes(b"replacement\n")
                try:
                    captured = (
                        toolchain_manifest_contract.artifact_size_policy
                        ._required_capture(
                            reader,
                            "toolchain/build/cupidc-contracts/manifest.json",
                            "Toolchain publication manifest",
                        )
                    )
                    _status, names = reader.directory_snapshot(
                        "toolchain/build/cupidc-contracts"
                    )
                    self.assertEqual(captured, original_manifest)
                    self.assertEqual(names, original_names)
                finally:
                    replacement_manifest.unlink()
                    replacement.rmdir()
                    replacement.parent.rmdir()
                    replacement.parent.parent.rmdir()
                    root.rmdir()
                    moved.rename(root)
                return _expected_report()

            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                side_effect=swap_root_back,
            ):
                report = toolchain_manifest_contract.verify_with_contract(
                    root, output, execution_manifest
                )
        self.assertEqual(report, _expected_report())

    @unittest.skipIf(os.name == "nt", "POSIX hard-link semantics are required")
    def test_pinned_reader_rechecks_replaced_wildcard_directories(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            watched = root / "toolchain/tests"
            watched.mkdir(parents=True)
            original_file = watched / "kept.h"
            original_file.write_bytes(b"unchanged\n")
            moved = root / "toolchain/original-tests"
            replacement = root / "toolchain/tests"
            replacement_file = replacement / "kept.h"
            added_file = replacement / "added.h"
            with toolchain_manifest_contract.artifact_size_policy._PinnedRepository(
                root
            ) as reader:
                reader.directory_snapshot("toolchain/tests")
                capture, issue = reader.capture(
                    "toolchain/tests/kept.h", read_payload=True
                )
                self.assertIsNone(issue)
                self.assertIsNotNone(capture)
                watched.rename(moved)
                replacement.mkdir()
                os.link(moved / "kept.h", replacement_file)
                added_file.write_bytes(b"new member\n")
                try:
                    with self.assertRaisesRegex(
                        toolchain_manifest_contract.artifact_size_policy.SizePolicyError,
                        "toolchain/tests changed",
                    ):
                        reader.require_unchanged()
                finally:
                    added_file.unlink()
                    replacement_file.unlink()
                    replacement.rmdir()
                    moved.rename(watched)
                reader.require_unchanged()

    def test_verify_rejects_noninteger_report_counts(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            wrong = _expected_report()
            wrong["artifact_count"] = 21.0
            with mock.patch.object(
                toolchain_manifest_contract,
                "_build_and_run_contract",
                return_value=wrong,
            ):
                with self.assertRaisesRegex(
                    toolchain_manifest_contract.ToolchainManifestContractError,
                    "returned invalid counts",
                ):
                    toolchain_manifest_contract.verify_with_contract(
                        root, output, execution_manifest
                    )

    def test_cli_reports_the_checked_cupid_contract_result(self):
        with mock.patch.object(
            toolchain_manifest_contract,
            "verify_with_contract",
            return_value=_expected_report(),
        ) as verify:
            with mock.patch("sys.stdout.write") as write:
                result = toolchain_manifest_contract.main(
                    [
                        "verify",
                        "--root",
                        ".",
                        "--output",
                        "toolchain/build/cupidc-contracts",
                        "--execution-manifest",
                        "bootstrap/seeds/i386-windows/manifest.json",
                        "--timeout",
                        "91",
                    ]
                )
        self.assertEqual(result, 0)
        verify.assert_called_once_with(
            Path("."),
            Path("toolchain/build/cupidc-contracts"),
            Path("bootstrap/seeds/i386-windows/manifest.json"),
            timeout=91,
        )
        write.assert_called_once_with(
            "Cupid Toolchain manifest: ok (22 artifacts)\n"
        )

    def test_cli_reports_a_controlled_failure(self):
        error = toolchain_manifest_contract.ToolchainManifestContractError(
            "manifest snapshot changed"
        )
        with mock.patch.object(
            toolchain_manifest_contract,
            "verify_with_contract",
            side_effect=error,
        ):
            with mock.patch("sys.stderr.write") as write:
                result = toolchain_manifest_contract.main(
                    [
                        "verify",
                        "--root",
                        ".",
                        "--output",
                        "toolchain/build/cupidc-contracts",
                        "--execution-manifest",
                        "bootstrap/seeds/i386-windows/manifest.json",
                    ]
                )
        self.assertEqual(result, 1)
        write.assert_called_once_with(
            "Toolchain manifest verification failed: "
            "manifest snapshot changed\n"
        )

    def test_cli_reports_an_outside_repository_path_without_a_traceback(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            outside = root.parent / "outside-toolchain-publication"
            with mock.patch("sys.stderr.write") as write:
                result = toolchain_manifest_contract.main(
                    [
                        "verify",
                        "--root",
                        str(root),
                        "--output",
                        str(outside),
                        "--execution-manifest",
                        str(root / "execution.json"),
                    ]
                )
        self.assertEqual(result, 1)
        self.assertTrue(
            write.call_args.args[0].startswith(
                "Toolchain manifest verification failed:"
            )
        )

    def test_cli_reports_a_malformed_live_seed_without_a_traceback(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            output, _manifest, _observations = _write_publication(root)
            seed = root / "bootstrap/seeds/i386-linux/manifest.json"
            seed.parent.mkdir(parents=True)
            seed.write_text(
                json.dumps(
                    {
                        "artifacts": [],
                        "build_plan": {"sources": []},
                        "schema": "cupid.bootstrap-seed.v1",
                    }
                ),
                encoding="ascii",
            )
            execution_manifest = root / "execution.json"
            execution_manifest.write_text("{}\n", encoding="ascii")
            with mock.patch.object(
                toolchain_manifest_contract,
                "_capture_live_manifest_closure",
                side_effect=REAL_CAPTURE_LIVE_CLOSURE,
            ):
                with mock.patch.object(
                    toolchain_manifest_contract.cupidc_toolchain_contracts,
                    "_contract_input_paths",
                    return_value=(),
                ):
                    with mock.patch("sys.stderr.write") as write:
                        result = toolchain_manifest_contract.main(
                            [
                                "verify",
                                "--root",
                                str(root),
                                "--output",
                                str(output),
                                "--execution-manifest",
                                str(execution_manifest),
                            ]
                        )
        self.assertEqual(result, 1)
        message = write.call_args.args[0]
        self.assertTrue(
            message.startswith("Toolchain manifest verification failed:")
        )
        self.assertNotIn("Traceback", message)


class ToolchainManifestLiveObserverTests(unittest.TestCase):
    uses_cupidbuild = False

    @classmethod
    def setUpClass(cls):
        cupidbuild = os.environ.get("CUPIDBUILD_SDK_PROGRAM")
        if cupidbuild:
            cls.program = Path(cupidbuild).resolve(strict=True)
            cls.uses_cupidbuild = True
            return
        configured = os.environ.get("CUPID_MANIFEST_LIVE_PROGRAM")
        if configured:
            cls.program = Path(configured).resolve(strict=True)
            return
        build = tempfile.TemporaryDirectory(prefix="cupid-manifest-live-build-")
        cls.addClassCleanup(build.cleanup)
        directory = Path(build.name)
        if os.environ.get("CUPID_MANIFEST_LIVE_CHECKED") == "1":
            from tests.cupidbuild_observer_build import build_checked_observer

            cls.program = directory / ("cupidbuild.exe" if os.name == "nt" else "cupidbuild.elf")
            cls.uses_cupidbuild = True
            seeds = build_checked_observer(directory / "source", cls.program, sdk_verifier=True)
            cls.addClassCleanup(bootstrap_toolchain.require_live_seed_inputs, *seeds)
        else:
            cls.program = _build_contract(directory, live_observer=True)

    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="cupid-manifest-live-")
        self.addCleanup(scratch.cleanup)
        directory = Path(scratch.name)
        self.root = directory / "repository"
        self.output, self.manifest, _ = _write_publication_at(self.root / "sdk")
        self.capture_fixture()
        self.release = Path("bootstrap/seeds/release.json")
        self.seed_path = Path(self.manifest["bootstrap"]["seed_manifest"]["path"])
        seed = json.loads((REPO_ROOT / self.seed_path).read_bytes())
        self.copy_files((self.release, self.seed_path,
                         *(self.seed_path.parent / row["file"] for row in seed["artifacts"])))

    def copy_files(self, paths):
        for path in paths:
            target = self.root / path
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(REPO_ROOT / path, target)

    def capture_fixture(self, *, aliases=False, long_paths=False, include_sdk_verifier=False,
                        include_sdk_link_worker=False, split=True):
        _rewrite_with_live_closure(self.output, self.manifest, windows_user_link_aliases=aliases,
                                   windows_long_paths=long_paths, include_sdk_verifier=include_sdk_verifier,
                                   include_sdk_link_worker=include_sdk_link_worker, split=split)
        self.copy_files(set(self.manifest["inputs"]) | set(self.manifest["bootstrap"]["source_inputs"]["files"]))

    def check_live(self, output="sdk", release=None):
        if self.uses_cupidbuild:
            arguments = [self.program, "verify-sdk", "--root", self.root, "--output", output]
            if release is not None:
                arguments.extend(("--seed-release", release))
        else:
            arguments = [self.program, "check-live", self.root, output]
            if release is not None:
                arguments.append(release)
        return subprocess.run(
            arguments, capture_output=True, text=True, timeout=60,
        )

    def publish_sdk(self, candidate, output, backup):
        platform = "i386-windows" if os.name == "nt" else "i386-linux"
        filename = "cupidbuild.exe" if os.name == "nt" else "cupidbuild.elf"
        program = self.program
        if not self.uses_cupidbuild:
            program = REPO_ROOT / "bootstrap/seeds" / platform / filename
        return subprocess.run(
            (program, "publish-sdk", "--root", self.root,
             "--candidate", candidate.relative_to(self.root).as_posix(),
             "--output", output.relative_to(self.root).as_posix(),
             "--backup", backup.relative_to(self.root).as_posix(),
             "--seed-release", self.release.as_posix(), "--retire-backup"),
            capture_output=True, text=True, timeout=60,
        )

    def sdk_publication_paths(self):
        if not self.uses_cupidbuild:
            # The checked PE and ELF seed publishers predate split contracts.
            self.capture_fixture(split=False)
        parent = self.root / "SDK publication"
        candidate = parent / ".cupidc-contracts-build-fixture" / "publication"
        output = parent / "cupidc-contracts"
        backup = parent / ".cupidc-contracts.backup-1"
        shutil.copytree(self.output, candidate)
        return candidate, output, backup

    def test_cupidbuild_installs_and_replaces_a_verified_sdk(self):
        candidate, output, backup = self.sdk_publication_paths()
        expected = {path.name: path.read_bytes() for path in candidate.iterdir()}
        verification = self.check_live()
        self.assertEqual((verification.returncode, verification.stderr), (0, ""))
        for previous_schema in (None, "cupid.toolchain-contracts.v2", "cupid.toolchain-contracts.v3"):
            with self.subTest(previous_schema=previous_schema):
                if previous_schema is not None:
                    shutil.copytree(self.output, candidate)
                if previous_schema == "cupid.toolchain-contracts.v2":
                    legacy = {"schema": previous_schema, "artifacts": self.manifest["artifacts"]}
                    (output / "manifest.json").write_text(json.dumps(legacy), encoding="ascii")
                result = self.publish_sdk(candidate, output, backup)
                self.assertEqual((result.returncode, result.stderr), (0, ""))
                self.assertEqual(result.stdout, verification.stdout)
                self.assertEqual({path.name: path.read_bytes() for path in output.iterdir()}, expected)
                self.assertFalse(candidate.exists())
                self.assertFalse(backup.exists())

    def test_cupidbuild_preserves_sdk_on_invalid_candidate_or_occupied_backup(self):
        candidate, output, backup = self.sdk_publication_paths()
        shutil.copytree(self.output, output)
        artifact = candidate / "cupidc-runtime-contract.elf"
        original = artifact.read_bytes()
        corrupted = bytes([original[0] ^ 1]) + original[1:]
        previous = {path.name: path.read_bytes() for path in output.iterdir()}
        artifact.write_bytes(corrupted)
        result = self.publish_sdk(candidate, output, backup)
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("artifact observation differs", result.stderr)
        self.assertEqual(artifact.read_bytes(), corrupted)
        self.assertFalse(backup.exists())
        self.assertEqual({path.name: path.read_bytes() for path in output.iterdir()}, previous)

        artifact.write_bytes(original)
        backup.mkdir()
        sentinel = backup / "existing"
        sentinel.write_bytes(b"preserve")
        result = self.publish_sdk(candidate, output, backup)
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("SDK backup path is occupied", result.stderr)
        self.assertEqual(sentinel.read_bytes(), b"preserve")
        self.assertEqual({path.name: path.read_bytes() for path in output.iterdir()}, previous)
        self.assertEqual({path.name: path.read_bytes() for path in candidate.iterdir()}, previous)

    def test_checks_the_live_sdk_without_a_file_observation_request(self):
        result = self.check_live()
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        expected = _expected_report()
        expected.update(bootstrap_source_input_count=self.manifest["bootstrap"]["source_inputs"]["count"],
                        input_count=168)
        self.assertEqual(result.stdout, json.dumps(expected, separators=(",", ":"), sort_keys=True) + "\n")

    def test_cupidbuild_rejects_invalid_sdk_arguments(self):
        if not self.uses_cupidbuild:
            self.skipTest("exercises the CupidBuild CLI")
        for options in (("--root", self.root), ("--output", "sdk"),
                        ("--root", self.root, "--output"),
                        ("--root", self.root, "--output", "sdk", "--output", "sdk"),
                        ("--root", self.root, "--output", "sdk", "--seed-release", ""),
                        ("--root", self.root, "--output", "sdk", "--unknown")):
            with self.subTest(options=options):
                result = subprocess.run([self.program, "verify-sdk", *options],
                                        capture_output=True, text=True, timeout=60)
                self.assertEqual((result.returncode, result.stdout), (2, ""))
                self.assertIn("cupidbuild verify-sdk", result.stderr)

    def test_cupidbuild_accepts_a_unicode_repository_root(self):
        if not self.uses_cupidbuild:
            self.skipTest("exercises the CupidBuild CLI")
        unicode_root = self.root.with_name("Cupid café 漢字")
        self.root.rename(unicode_root)
        self.root = unicode_root
        result = self.check_live()
        self.assertEqual((result.returncode, result.stderr), (0, ""))

    def test_checks_explicit_alias_and_long_path_profiles(self):
        for long_paths in (False, True):
            with self.subTest(long_paths=long_paths):
                self.capture_fixture(aliases=True, long_paths=long_paths)
                result = self.check_live()
                self.assertEqual((result.returncode, result.stderr), (0, ""))
                self.assertEqual(json.loads(result.stdout)["bootstrap_source_input_count"],
                                 self.manifest["bootstrap"]["source_inputs"]["count"])

    def test_checks_an_sdk_from_a_producer_with_the_linked_verifier(self):
        self.capture_fixture(aliases=True, long_paths=True, include_sdk_verifier=True)
        result = self.check_live()
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertEqual(json.loads(result.stdout)["bootstrap_source_input_count"], 144)
        source = self.root / bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_PATH.lstrip("/")
        source.write_bytes(source.read_bytes() + b"\n")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn(bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_PATH.lstrip("/"), result.stderr)

    def test_checks_the_bound_sdk_link_worker_source(self):
        self.capture_fixture(include_sdk_verifier=True, include_sdk_link_worker=True)
        result = self.check_live()
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertEqual(json.loads(result.stdout)["input_count"], 169)
        REAL_VERIFY_PUBLICATION_INPUTS(self.root, self.manifest)
        source = self.root / SDK_LINK_WORKER_INPUT
        payload = source.read_bytes()
        source.write_bytes(bytes((payload[0] ^ 1,)) + payload[1:])
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn(SDK_LINK_WORKER_INPUT, result.stderr)
        with self.assertRaisesRegex(
            toolchain_manifest_contract.cupidc_toolchain_contracts.ContractError,
            "published contract inputs differ",
        ):
            REAL_VERIFY_PUBLICATION_INPUTS(self.root, self.manifest)

    def test_accepts_pre_split_comparisons_with_their_original_inputs(self):
        for worker in (False, True):
            with self.subTest(worker=worker):
                self.capture_fixture(include_sdk_verifier=worker, include_sdk_link_worker=worker, split=False)
                result = self.check_live()
                self.assertEqual((result.returncode, result.stderr), (0, ""))
                self.assertEqual(json.loads(result.stdout)["input_count"], 126 if worker else 125)

    def test_accepts_disassembler_only_split_with_its_original_inputs(self):
        for worker in (False, True):
            with self.subTest(worker=worker):
                self.capture_fixture(include_sdk_verifier=worker, include_sdk_link_worker=worker)
                for path in list(self.manifest["inputs"]):
                    if path.startswith("toolchain/tests/cupidc_object/"):
                        del self.manifest["inputs"][path]
                self.manifest["input_count"] = len(self.manifest["inputs"])
                objects = self.manifest["object_comparisons"]
                for name in list(objects):
                    if name.startswith("cupidc-object-"):
                        del objects[name]
                (self.output / "manifest.json").write_text(json.dumps(self.manifest), encoding="ascii")
                result = self.check_live()
                self.assertEqual((result.returncode, result.stderr), (0, ""))
                self.assertEqual(json.loads(result.stdout)["input_count"], 129 if worker else 128)
                toolchain_manifest_contract.cupidc_toolchain_contracts.verify_publication(self.output)

    def test_rejects_an_unlisted_object_header(self):
        header = self.root / "toolchain/tests/cupidc_object/extra.h"
        header.write_bytes(b"/* unlisted */\n")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("input membership", result.stderr)

    def test_rejects_an_unlisted_disassembler_header(self):
        header = self.root / "toolchain/tests/cupiddis/extra.h"
        header.write_bytes(b"/* unlisted */\n")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("input membership", result.stderr)

    def test_rejects_missing_module_comparisons(self):
        sdk = toolchain_manifest_contract.cupidc_toolchain_contracts
        objects = self.manifest["object_comparisons"]
        for omitted in (("cupiddis-images",), ("cupiddis-raw",), ("cupidc-object-support",),
                        tuple(name for name in objects if name.startswith("cupidc-object-")),
                        tuple(sdk.CONTRACT_MODULES)):
            with self.subTest(omitted=omitted):
                self.manifest["object_comparisons"] = {
                    name: record for name, record in objects.items() if name not in omitted
                }
                (self.output / "manifest.json").write_text(json.dumps(self.manifest), encoding="ascii")
                result = self.check_live()
                self.assertEqual((result.returncode, result.stdout), (1, ""))
                self.assertIn("comparison", result.stderr)
                with self.assertRaisesRegex(sdk.ContractError, "object comparison"):
                    sdk.verify_publication(self.output)

    def test_rejects_a_missing_sdk_link_worker_binding(self):
        self.capture_fixture(include_sdk_verifier=True, include_sdk_link_worker=True)
        inputs = self.manifest["inputs"]
        inputs["toolchain/hosted/other_worker.cc"] = inputs.pop(SDK_LINK_WORKER_INPUT)
        (self.output / "manifest.json").write_text(json.dumps(self.manifest), encoding="ascii")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("manifest input path inventory differs", result.stderr)

    def test_sdk_link_worker_requires_the_verifier_enabled_producer(self):
        from tests.bootstrap_seed_fixture_profiles import historical_disk_manifest

        self.capture_fixture(include_sdk_link_worker=True)
        checked_plan = historical_disk_manifest(json.loads((self.root / self.seed_path).read_bytes()))
        plan = bootstrap_toolchain._candidate_build_plan(checked_plan["build_plan"])
        bootstrap = self.manifest["bootstrap"]
        bootstrap["build_plan_sha256"] = bootstrap_toolchain._build_plan_sha256(plan)
        snapshot = bootstrap["source_inputs"]
        del snapshot["files"][bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_PATH.lstrip("/")]
        snapshot["count"] = len(snapshot["files"])
        snapshot["sha256"] = toolchain_manifest_contract.cupidc_toolchain_contracts._snapshot_sha256(
            snapshot["files"])
        self.manifest["tool_fixed_point"]["c_objects"] = len(plan["sources"])
        (self.output / "manifest.json").write_text(json.dumps(self.manifest), encoding="ascii")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("SDK linker input requires the verifier-enabled producer", result.stderr)

    def test_rejects_artifact_input_and_seed_membership_drift(self):
        artifact = self.output / "cupidc-cupidc.elf"
        seed_manifest = self.root / self.seed_path
        mutations = (
            (artifact, b"!" * artifact.stat().st_size, "artifact observation differs"),
            (self.output / "extra", b"extra", "publication membership"),
            (self.root / "toolchain/tests/new-input.inc", b"added", "input membership"),
            (self.root / "bootstrap/seeds/i386-linux/extra.ELF", b"added", "seed membership"),
            (seed_manifest, seed_manifest.read_bytes() + b"\n", "manifest bootstrap plan identity differs"),
        )
        for path, payload, diagnostic in mutations:
            with self.subTest(path=path.relative_to(self.root)):
                previous = path.read_bytes() if path.exists() else None
                path.write_bytes(payload)
                try:
                    result = self.check_live()
                    self.assertEqual((result.returncode, result.stdout), (1, ""))
                    self.assertIn(diagnostic, result.stderr)
                finally:
                    if previous is None:
                        path.unlink()
                    else:
                        path.write_bytes(previous)
        self.assertEqual(self.check_live().returncode, 0)

    def test_accepts_an_explicit_reviewed_release_and_rejects_unsafe_paths(self):
        alternative = self.release.with_name("reviewed.json")
        shutil.copyfile(self.root / self.release, self.root / alternative)
        self.assertEqual(self.check_live(release=alternative.as_posix()).returncode, 0)
        result = self.check_live("sdk/../sdk")
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("arguments are invalid", result.stderr)
        result = self.check_live(release="../release.json")
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("arguments are invalid", result.stderr)

    def test_rejects_malformed_release_and_seed_identity_drift(self):
        release_path = self.root / self.release
        original = release_path.read_bytes()
        release_path.write_bytes(original + b"\0")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("release", result.stderr)
        release = json.loads(original)
        next(row for row in release["artifacts"] if row["format"] == "elf32")["sha256"] = "0" * 64
        release_path.write_text(json.dumps(release), encoding="ascii")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("release", result.stderr)
        release_path.write_bytes(original)
        self.assertEqual(self.check_live().returncode, 0)

    def test_rejects_the_wrong_elf_entry_even_when_both_records_match_it(self):
        seed_path = self.root / self.seed_path
        seed = json.loads(seed_path.read_bytes())
        artifact = next(row for row in seed["artifacts"] if row["name"] == "cupidasm")
        image_path = seed_path.with_name(artifact["file"])
        image = bytearray(image_path.read_bytes())
        struct.pack_into("<I", image, 24, 0x08048001)
        image_path.write_bytes(image)
        artifact["sha256"] = hashlib.sha256(image).hexdigest()
        seed_bytes = json.dumps(seed).encode("ascii")
        seed_path.write_bytes(seed_bytes)
        self.manifest["bootstrap"]["seed_manifest"]["sha256"] = hashlib.sha256(seed_bytes).hexdigest()
        (self.output / "manifest.json").write_text(json.dumps(self.manifest), encoding="ascii")
        release_path = self.root / self.release
        release = json.loads(release_path.read_bytes())
        identity = next(row for row in release["artifacts"]
                        if row["format"] == "elf32" and row["name"] == "cupidasm")
        identity["sha256"] = artifact["sha256"]
        release_path.write_text(json.dumps(release), encoding="ascii")
        result = self.check_live()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("seed executable profile differs", result.stderr)


class ToolchainManifestLiveCandidateTests(unittest.TestCase):
    def test_python_guards_keep_the_selected_sdk_source_and_fixed_point(self):
        with tempfile.TemporaryDirectory() as directory:
            output, manifest, _ = _write_publication(Path(directory))
            _rewrite_with_live_closure(output, manifest, windows_user_link_aliases=True,
                                      windows_long_paths=True, include_sdk_verifier=True)
            contracts = toolchain_manifest_contract.cupidc_toolchain_contracts
            self.assertEqual(contracts.verify_publication(output), manifest)
            REAL_VERIFY_PUBLICATION_INPUTS(REPO_ROOT, manifest)
            objects, tools = contracts._bootstrap_stage_paths(output, include_sdk_verifier=True)
            self.assertEqual(len(objects), 46)
            self.assertEqual(len(tools), 6)
            self.assertEqual(objects[bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_NAME].suffix, ".o")

            logical = bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_PATH.lstrip("/")
            with toolchain_manifest_contract.artifact_size_policy._PinnedRepository(REPO_ROOT) as reader:
                inputs, bootstrap, _, seed_bytes, _, _ = REAL_CAPTURE_LIVE_CLOSURE(
                    reader, REPO_ROOT, manifest)
                self.assertEqual(len(bootstrap), 144)
                REAL_REQUIRE_LIVE_MEMBERSHIP(reader, inputs, bootstrap, seed_bytes, include_sdk_verifier=True)
                with self.assertRaisesRegex(toolchain_manifest_contract.ToolchainManifestContractError,
                                            "input membership changed"):
                    REAL_REQUIRE_LIVE_MEMBERSHIP(
                        reader, inputs, tuple(row for row in bootstrap if row[0] != logical),
                        seed_bytes, include_sdk_verifier=True)

            manifest["tool_fixed_point"]["c_objects"] -= 1
            (output / "manifest.json").write_text(json.dumps(manifest), encoding="ascii")
            with self.assertRaisesRegex(contracts.ContractError, "fixed-point record differs"):
                contracts.verify_publication(output)

    def test_live_candidate_closure_includes_new_producer_modules(self):
        with tempfile.TemporaryDirectory() as directory:
            output, manifest, _ = _write_publication(Path(directory))
            _rewrite_with_live_closure(output, manifest)
            expected = manifest["bootstrap"]["source_inputs"]["files"]
            with toolchain_manifest_contract.artifact_size_policy._PinnedRepository(
                REPO_ROOT
            ) as reader:
                inputs, bootstrap, _, seed_bytes, _, _ = REAL_CAPTURE_LIVE_CLOSURE(
                    reader, REPO_ROOT, manifest
                )
                self.assertEqual({row[0] for row in bootstrap}, set(expected))
                linked_sdk = bootstrap_toolchain.CUPIDBUILD_SDK_SOURCE_PATH.lstrip("/") in expected
                self.assertEqual(len(bootstrap), 139 + int(linked_sdk))
                REAL_REQUIRE_LIVE_MEMBERSHIP(reader, inputs, bootstrap, seed_bytes)
                for omitted in (
                    "toolchain/cupidbuild_artifacts.cc",
                    "toolchain/artifact_size_policy.cc",
                    "toolchain/user_syscall_abi.cc",
                    "toolchain/cupidbuild_user_abi.cc",
                    "toolchain/fat16_stage.cc",
                    "toolchain/fat16_names.cc",
                    "toolchain/disk_image.cc",
                    "toolchain/fat16_name_profiles.inc",
                    "toolchain/cupidbuild_jpeg.h",
                    "toolchain/cupidobj_iso.inc",
                    "toolchain/hosted/i386-linux/include/cupid_runtime.h",
                ):
                    with self.subTest(omitted=omitted):
                        with self.assertRaisesRegex(
                            toolchain_manifest_contract.ToolchainManifestContractError,
                            "input membership changed",
                        ):
                            REAL_REQUIRE_LIVE_MEMBERSHIP(
                                reader, inputs,
                                tuple(row for row in bootstrap if row[0] != omitted),
                                seed_bytes,
                            )


if __name__ == "__main__":
    unittest.main()
