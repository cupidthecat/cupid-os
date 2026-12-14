"""Check the private SDK worker against the reference bundle, objects and programs."""

import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import Mock

from tools.bootstrap_toolchain import (
    BootstrapError, CANDIDATE_TOOL_NAMES, EXPECTED_WINDOWS_TARGET, ToolRunner, WINDOWS_TOOL_IMPORTS,
    _build_native_sdk_generation, _candidate_build_plan, _compiler_stage_sources, _sdk_generation_request,
    _sdk_generation_worker, _validate_i386_relocatable, _validate_static_i386_elf,
    _validate_static_i386_pe32,
    _build_windows_stage, _windows_build_plan, _windows_generation_request, _windows_plan_configuration,
)
from tools.cupidc_toolchain_contracts import (
    CONTRACT_MODULES, CONTRACT_PLANS, CONTRACT_QUOTED_INCLUDE_ROOTS, GNU_CONTRACT_SOURCES, ContractError,
    KERNEL_LANG_SOURCES, MANIFEST_AUTHOR_SOURCE, SDK_STAGE_LINK_SOURCE, TARGET_ENTRY, TOOL_PUBLIC_NAMES,
    _append_author_bytes, _append_author_observations, _append_author_pairs,
    _append_author_seed_reference, _append_author_tail, _capture_stage_pairs,
    _encode_manifest_seed_context,
    _snapshot_contract_inputs, _stage_sdk_author_request, _write_contract_bundle,
    _write_sdk_source_bundle_request,
)


WORKER = os.environ.get("CUPID_SDK_LINK_WORKER")
RUNTIME_WORKER = os.environ.get("CUPID_SDK_RUNTIME_WORKER")
GENERATION_BUILDER = os.environ.get("CUPID_SDK_GENERATION_BUILDER")
WINDOWS_GENERATION_BUILDER = os.environ.get("CUPID_SDK_WINDOWS_GENERATION_BUILDER")
WINDOWS_AUTHOR_RUNNER = os.environ.get("CUPID_SDK_WINDOWS_AUTHOR_RUNNER")
BOOTSTRAP_STAGE = os.environ.get("CUPID_SDK_LINK_BOOTSTRAP_STAGE")
REFERENCE_STAGE = os.environ.get("CUPID_SDK_LINK_REFERENCE_STAGE")
LINKER = "cupidld.exe" if os.name == "nt" else "cupidld.elf"
COMPILER = "cupidc.exe" if os.name == "nt" else "cupidc.elf"
DEPENDENCY_OBJECTS = (
    {name + ".o" for plan in CONTRACT_PLANS for name in plan.link_objects}
    - {"as_elf.o", "contract.o", *(name + ".o" for name in CONTRACT_MODULES)}
)
CONTRACT_IMAGES = tuple((plan.name, plan.artifact) for plan in CONTRACT_PLANS) + (
    ("runtime", "cupidc-runtime-contract.elf"),
)


@unittest.skipUnless(RUNTIME_WORKER or WORKER, "requires an SDK worker")
class SdkPublicationStagingTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK publication ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.worker = Path(RUNTIME_WORKER or WORKER).resolve()
        self.publication = self.root / "publication"
        self.publication.mkdir()
        self.contracts = self.root / "source/contract-stage-four"
        self.contracts.mkdir(parents=True)
        stage = self.root / "bootstrap/stage-four"
        stage.mkdir(parents=True)
        self.inputs = {image: self.contracts / image for _, image in CONTRACT_IMAGES}
        self.inputs.update({name: stage / f"{role}.elf" for role, name in TOOL_PUBLIC_NAMES.items()})
        for name, source in self.inputs.items():
            source.write_bytes((name + "\n").encode("ascii") * 4500)

    def run_staging(self):
        return ToolRunner(self.root).run(self.worker, ("stage-publication", self.root), 60)

    def test_stages_every_named_artifact_with_exact_bytes_and_no_transaction_files(self):
        result = self.run_staging()
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual({path.name for path in self.publication.iterdir()}, self.inputs.keys())
        for name, source in self.inputs.items():
            expected = (name + "\n").encode("ascii") * 4500
            self.assertEqual((self.publication / name).read_bytes(), expected, name)
            self.assertEqual(source.read_bytes(), expected, name)

    def test_missing_or_empty_source_stops_staging(self):
        source = self.contracts / "core-contract.elf"
        source.unlink()
        for contents, diagnostic in ((None, "core-contract.elf"), (b"", "source is empty")):
            with self.subTest(contents=contents):
                if contents is not None:
                    source.write_bytes(contents)
                result = self.run_staging()
                self.assertEqual((result.returncode, result.stdout), (1, ""))
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(list(self.publication.iterdir()), [])

    def test_a_preexisting_destination_is_kept_even_when_empty(self):
        existing = self.publication / "core-contract.elf"
        existing.touch()
        result = self.run_staging()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("empty private publication directory", result.stderr)
        self.assertEqual(list(self.publication.iterdir()), [existing])
        self.assertEqual(existing.read_bytes(), b"")

    def test_rejects_a_symlink_with_the_correct_source_bytes(self):
        source = self.contracts / "core-contract.elf"
        target = self.root / "other.elf"
        source.rename(target)
        try:
            source.symlink_to(target)
        except OSError as error:
            self.skipTest(f"cannot make a file symlink: {error}")
        result = self.run_staging()
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("core-contract.elf", result.stderr)
        self.assertEqual(list(self.publication.iterdir()), [])


@unittest.skipUnless(RUNTIME_WORKER or WORKER, "requires an SDK worker")
class SdkAuthorRequestTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK author ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.worker = Path(RUNTIME_WORKER or WORKER).resolve()
        self.bootstrap_snapshot = "1" * 64
        self.seed_path = "bootstrap/seeds/i386-linux/manifest.json"
        self.seed_directory = self.root / "manifest-author-seed"
        self.seed_directory.mkdir()
        self.seed_manifest = b"frozen seed manifest\n"
        (self.seed_directory / "manifest.json").write_bytes(self.seed_manifest)
        self.seed_observations = []
        for name in sorted(("cupidasm", "cupidbuild", "cupidc", "cupiddis", "cupidld", "cupidobj")):
            data = name.encode("ascii") * 10000
            filename = name + ".elf"
            (self.seed_directory / filename).write_bytes(data)
            self.seed_observations.append((filename, 1, len(data), hashlib.sha256(data).hexdigest()))
        self.prefix = b"CUPMAN5\0" + _encode_manifest_seed_context(
            {
                "build_plan_sha256": "2" * 64,
                "artifacts": [
                    {"file": name, "size": size, "sha256": digest}
                    for name, _, size, digest in self.seed_observations
                ],
            },
            hashlib.sha256(self.seed_manifest).hexdigest(),
        )
        self.observations = (("core-published.elf",), ("parts/header.h", "types.h"), ("build.cc", "types.h"))
        for directory, names in zip(("publication", "source", "source"), self.observations, strict=True):
            for name in names:
                path = self.root / directory / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(name.encode("ascii") * 7654 if name != "types.h" else b"")
        self.output = self.root / "toolchain-manifest-author-request.bin"
        roles = (
            ("source/contract-stage-", "core", "core-contract.o"),
            ("source/contract-stage-", "core", "core-contract.elf"),
            ("bootstrap/stage-", "start", "start.o"),
            ("bootstrap/stage-", "cupidasm", "cupidasm.elf"),
        )
        self.lanes = []
        for directory, name, leaf in roles:
            stages = []
            for stage in ("three", "four"):
                source = self.root / (directory + stage) / leaf
                source.parent.mkdir(parents=True, exist_ok=True)
                # Keep the two sides distinct and larger than one streaming block.
                source.write_bytes((name + "\0" + stage).encode("ascii") * 10000)
                stages.append({name: source})
            self.lanes.append(tuple(stages))

    def stage_request(self, checkout=None):
        _stage_sdk_author_request(self.root, self.worker, self.prefix, self.observations,
                                  self.bootstrap_snapshot, self.seed_path, self.lanes, checkout=checkout)

    def expected_request(self):
        expected = bytearray(self.prefix)
        for directory, names in zip(("publication", "source", "source"), self.observations, strict=True):
            observed = []
            for name in names:
                data = (self.root / directory / name).read_bytes()
                observed.append((name, 1, len(data), hashlib.sha256(data).hexdigest()))
            _append_author_observations(expected, observed)
        _append_author_tail(expected, self.bootstrap_snapshot, self.seed_path,
                            self.seed_manifest, self.seed_observations)
        for first, second in self.lanes:
            _append_author_pairs(expected, _capture_stage_pairs(first, second, "fixture"))
        return expected

    def test_stages_the_same_request_as_python_observations_and_pair_capture(self):
        self.stage_request()
        self.assertEqual(self.output.read_bytes(), self.expected_request())
        self.assertFalse(any(path.name.startswith(".cupidbuild-") for path in self.root.iterdir()))

    def test_captures_checkout_sources_without_private_source_copies(self):
        expected = self.expected_request()
        with tempfile.TemporaryDirectory(prefix="cupid SDK checkout ") as temporary:
            checkout = Path(temporary).resolve()
            for names in self.observations[1:]:
                for name in names:
                    original = self.root / "source" / name
                    if original.is_file():
                        target = checkout / name
                        target.parent.mkdir(parents=True, exist_ok=True)
                        original.replace(target)
            self.stage_request(checkout)
            self.assertEqual(self.output.read_bytes(), expected)

            (checkout / "types.h").unlink()
            plan = self.root / "sdk-author.plan"
            digest = hashlib.sha256(plan.read_bytes()).hexdigest()
            result = ToolRunner(self.root).run(
                self.worker, ("stage-author-request", self.root, digest, checkout), 120,
            )
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("cannot observe types.h", result.stderr)
            self.assertEqual(self.output.read_bytes(), expected)

    def test_legacy_plan_replays_the_precomputed_seed_tail(self):
        self.stage_request()
        plan = self.root / "sdk-author.plan"
        reference = bytearray()
        _append_author_seed_reference(reference, self.bootstrap_snapshot, self.seed_path)
        tail = bytearray()
        _append_author_tail(tail, self.bootstrap_snapshot, self.seed_path,
                            self.seed_manifest, self.seed_observations)
        legacy_tail = bytearray()
        _append_author_bytes(legacy_tail, tail)
        legacy = b"CUPARQ2\n" + plan.read_bytes()[8:].replace(reference, legacy_tail, 1)
        plan.write_bytes(legacy)
        self.output.unlink()
        result = ToolRunner(self.root).run(
            self.worker, ("stage-author-request", self.root, hashlib.sha256(legacy).hexdigest()), 60,
        )
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertEqual(self.output.read_bytes(), self.expected_request())

    def test_rejects_changed_framing_and_authority_without_replacing_the_request(self):
        self.stage_request()
        plan = self.root / "sdk-author.plan"
        clean = plan.read_bytes()
        previous = self.output.read_bytes()
        unsorted = clean.replace(b"parts/header.h", b"zzzzz/header.h")
        for bad, digest, diagnostic in (
            (clean, "0" * 64, "frozen author plan digest changed"),
            (clean + b"x", hashlib.sha256(clean + b"x").hexdigest(), "trailing input"),
            (clean[:8], hashlib.sha256(clean[:8]).hexdigest(), "invalid captured author prefix"),
            (clean.replace(b"parts/header.h", b"../ts/header.h"),
             hashlib.sha256(clean.replace(b"parts/header.h", b"../ts/header.h")).hexdigest(),
             "invalid observation path"),
            (unsorted, hashlib.sha256(unsorted).hexdigest(), "observation paths must be sorted and unique"),
            (clean.replace(b"core-contract.o", b"../contract.x.o"),
             hashlib.sha256(clean.replace(b"core-contract.o", b"../contract.x.o")).hexdigest(),
             "invalid stage pair name or file"),
            (clean.replace(b"i386-linux", b"i386-other"),
             hashlib.sha256(clean.replace(b"i386-linux", b"i386-other")).hexdigest(),
             "invalid author seed path"),
            (clean.replace(b"cupidc.elf", b"../seed.el"),
             hashlib.sha256(clean.replace(b"cupidc.elf", b"../seed.el")).hexdigest(),
             "invalid captured author seed file name"),
        ):
            with self.subTest(diagnostic=diagnostic):
                plan.write_bytes(bad)
                result = ToolRunner(self.root).run(
                    self.worker, ("stage-author-request", self.root, digest), 60,
                )
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(self.output.read_bytes(), previous)

    def test_rejects_missing_or_changed_frozen_seed_and_keeps_the_request(self):
        self.stage_request()
        previous = self.output.read_bytes()
        digest = hashlib.sha256((self.root / "sdk-author.plan").read_bytes()).hexdigest()
        runner = ToolRunner(self.root)
        for name, diagnostic in (
            ("manifest.json", "frozen author seed manifest digest changed"),
            ("cupidc.elf", "frozen author seed observations differ"),
        ):
            with self.subTest(name=name):
                path = self.seed_directory / name
                original = path.read_bytes()
                path.write_bytes(bytes([original[0] ^ 1]) + original[1:])
                result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
                self.assertEqual(result.returncode, 1, result.stdout)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(self.output.read_bytes(), previous)
                path.unlink()
                result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
                self.assertEqual(result.returncode, 1, result.stdout)
                self.assertEqual(self.output.read_bytes(), previous)
                path.write_bytes(original)
        self.output.unlink()
        result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertEqual(self.output.read_bytes(), previous)

    def test_failed_stage_capture_preserves_an_existing_request_and_allows_recovery(self):
        self.stage_request()
        clean = (self.root / "sdk-author.plan").read_bytes()
        digest = hashlib.sha256(clean).hexdigest()
        previous = self.output.read_bytes()
        last = self.lanes[-1][-1]["cupidasm"]
        last.unlink()
        result = ToolRunner(self.root).run(
            self.worker, ("stage-author-request", self.root, digest), 60,
        )
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn("bootstrap/stage-four/cupidasm.elf", result.stderr)
        self.assertEqual(self.output.read_bytes(), previous)
        last.write_bytes(b"restored")
        result = ToolRunner(self.root).run(
            self.worker, ("stage-author-request", self.root, digest), 60,
        )
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertTrue(self.output.read_bytes().endswith(b"restored"))

    def test_missing_observation_keeps_the_request_until_capture_can_finish(self):
        self.stage_request()
        previous = self.output.read_bytes()
        digest = hashlib.sha256((self.root / "sdk-author.plan").read_bytes()).hexdigest()
        assembly = self.root / "source/build.cc"
        contents = assembly.read_bytes()
        assembly.unlink()
        runner = ToolRunner(self.root)
        result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn("cannot observe source/build.cc", result.stderr)
        self.assertEqual(self.output.read_bytes(), previous)
        assembly.write_bytes(contents)
        result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.assertEqual(self.output.read_bytes(), previous)
        changed = bytes([contents[0] ^ 1]) + contents[1:]
        assembly.write_bytes(changed)
        result = runner.run(self.worker, ("stage-author-request", self.root, digest), 60)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        old_sha = hashlib.sha256(contents).hexdigest().encode("ascii")
        new_sha = hashlib.sha256(changed).hexdigest().encode("ascii")
        self.assertEqual(self.output.read_bytes(), previous.replace(old_sha, new_sha, 1))

    def test_plan_rejects_substituting_a_stage_directory(self):
        first, _ = self.lanes[0]
        first["core"] = first["core"].with_name("..") / "core-contract.o"
        with self.assertRaisesRegex(ContractError, "SDK author stage paths differ"):
            self.stage_request()
        self.assertFalse((self.root / "sdk-author.plan").exists())
        self.assertFalse(self.output.exists())


class SdkStagePlanTests(unittest.TestCase):
    def test_native_compile_roles_match_the_legacy_source_options_and_budgets(self):
        root = Path(__file__).resolve().parents[1]
        text = (root / SDK_STAGE_LINK_SOURCE).read_text(encoding="utf-8")
        _, declaration, definition = text.partition("sdk_contract_compiles[] = {")
        table, end, _ = definition.partition("};")
        self.assertTrue(declaration and end, "SDK compile plans are missing")
        rows = re.findall(
            r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*(NULL|"[^"]+")\s*,\s*(\d+)u\s*,\s*'
            r'(0|SDK_COMPILE_GNU)\s*\}',
            table,
        )
        plans = [(plan.name, plan.source, plan.compile_timeout) for plan in CONTRACT_PLANS]
        plans.extend((role, path, 900) for role, path in CONTRACT_MODULES.items())
        plans.extend((
            ("as_elf", "kernel/lang/as_elf.cc", 360),
            ("runtime", "toolchain/tests/hosted_i386_runtime_contract.cc", 360),
        ))
        expected = []
        for role, source, seconds in plans:
            includes = CONTRACT_QUOTED_INCLUDE_ROOTS.get(source, ())
            if source in KERNEL_LANG_SOURCES:
                includes = ("/kernel/lang", *includes)
            self.assertLessEqual(len(includes), 1, source)
            include = f'"{includes[0]}"' if includes else "NULL"
            profile = "SDK_COMPILE_GNU" if source in GNU_CONTRACT_SOURCES else "0"
            expected.append((role, "/" + source, include, str(seconds * 1000), profile))
        self.assertCountEqual(rows, expected)


class WindowsSdkGenerationPlanTests(unittest.TestCase):
    def setUp(self):
        checkout = Path(__file__).resolve().parents[1]
        seed = checkout / "bootstrap/seeds/i386-linux/manifest.json"
        linux = _candidate_build_plan(json.loads(seed.read_bytes())["build_plan"], include_sdk_verifier=True)
        self.plan = _windows_build_plan(linux, utf8=True, long_paths=True, user_link_aliases=True,
                                        observer_workers=True)
        temporary = tempfile.TemporaryDirectory(prefix="Cupid Windows generation ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.producer_root = self.root / "previous"
        self.producer_root.mkdir()
        self.producers = {}
        for name in ("cupidc", "cupidasm", "cupidld", "cupiddis"):
            path = self.producer_root / f"{name}.exe"
            path.write_bytes(name.encode("ascii"))
            self.producers[name] = path

    def test_request_binds_the_reviewed_windows_jobs_and_four_producers(self):
        directory, payload = _windows_generation_request(self.producers, self.plan)
        self.assertTrue(_windows_plan_configuration(self.plan).generation_scheduler)
        self.assertEqual(directory, self.producer_root)
        self.assertEqual(payload[:8], b"CUPWIN1\n")
        self.assertEqual(payload[8:136], b"".join(
            hashlib.sha256(path.read_bytes()).digest() for path in self.producers.values()
        ))
        self.assertEqual(hashlib.sha256(payload[136:]).hexdigest(),
                         "8d143a78c47f3bd81368ba5ec5421db2af89a426246286f4b9240547fc4c02d5")

    def test_a_changed_link_order_and_a_foreign_producer_are_rejected(self):
        links = self.plan["links"]["cupidbuild"]
        links.reverse()
        with self.assertRaisesRegex(BootstrapError, "requires the checked Windows SDK plan"):
            _windows_generation_request(self.producers, self.plan)
        links.reverse()
        self.producers["cupiddis"] = self.root / "cupiddis.exe"
        with self.assertRaisesRegex(BootstrapError, "must share a stage directory"):
            _windows_generation_request(self.producers, self.plan)

    def test_a_later_generation_requires_the_preceding_scheduler(self):
        worker = self.producer_root / "cupidbuild.exe"
        self.producers["cupidbuild"] = worker
        runner = Mock(spec=ToolRunner)
        arguments = ("sdk-generation", "--protocol")
        runner.run.return_value = subprocess.CompletedProcess(
            arguments, 2, "", "usage: cupidbuild assemble-cupidasm-object --seed-manifest MANIFEST\n",
        )
        output = self.root / "stage-three"
        with self.assertRaisesRegex(BootstrapError, "predecessor lacks the Windows SDK generation scheduler"):
            _build_windows_stage(runner, self.root, output, self.producers, self.plan, "stage three")
        runner.run.assert_called_once_with(worker, arguments, 30)
        self.assertEqual(list(output.iterdir()), [])

    @unittest.skipUnless(WINDOWS_GENERATION_BUILDER, "requires a CupidBuild with the Windows SDK scheduler")
    def test_checked_cli_rejects_changed_jobs_and_a_foreign_linker_before_output(self):
        builder = Path(WINDOWS_GENERATION_BUILDER).resolve()
        protocol = subprocess.run((builder, "sdk-generation", "--protocol"), cwd=self.root,
                                  capture_output=True, timeout=30, check=True)
        self.assertEqual(protocol.stdout.replace(b"\r\n", b"\n"), b"CUPWIN1\n")
        self.assertEqual(protocol.stderr, b"")
        directory, original = _windows_generation_request(self.producers, self.plan)
        output = self.root / "stage-two"
        output.mkdir()
        request = self.root / "stage.request"
        command = (builder, "sdk-generation", self.root, directory, output.name, request.name)
        for data, diagnostic in (
            (original + b"x", b"invalid frozen Windows build request"),
            (original[:72] + bytes(32) + original[104:], b"producer digest differs for cupidld.exe"),
        ):
            with self.subTest(diagnostic=diagnostic):
                request.write_bytes(data)
                result = subprocess.run((*command, hashlib.sha256(data).hexdigest()), cwd=self.root,
                                        capture_output=True, timeout=30)
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(list(output.iterdir()), [])

    @unittest.skipUnless(WINDOWS_GENERATION_BUILDER, "requires a CupidBuild with the Windows SDK scheduler")
    def test_checked_cli_rejects_a_bad_compiler_image_before_building_peers(self):
        clang = shutil.which("clang")
        if clang is None:
            self.skipTest("the native fault fixture requires Clang")
        source = self.root / "bad_link.c"
        source.write_text(r'''
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    unsigned char object[52] = {0x7f, 'E', 'L', 'F', 1, 1, 1};
    const char *output = NULL;
    if (argc < 2) return 1;
    if (strcmp(argv[1], "--require-known") == 0) return 0;
    for (int i = 1; i + 1 < argc; ++i) {
        if (strcmp(argv[i], "-o") == 0) output = argv[i + 1];
    }
    if (!output) return 2;
    FILE *file = fopen(output + (output[0] == '/'), "wb");
    if (!file) return 3;
    object[16] = 1;
    object[18] = 3;
    object[20] = 1;
    if (strcmp(argv[1], "-m") == 0) fputs("malformed PE", file);
    else fwrite(object, 1, sizeof(object), file);
    return fclose(file) != 0;
}
''', encoding="ascii")
        executable = self.root / "bad_link.exe"
        subprocess.run((clang, "-D_CRT_SECURE_NO_WARNINGS", source, "-o", executable),
                       capture_output=True, timeout=30, check=True)
        for path in self.producers.values():
            shutil.copyfile(executable, path)
        directory, payload = _windows_generation_request(self.producers, self.plan)
        request = self.root / "stage.request"
        request.write_bytes(payload)
        output = self.root / "stage-two"
        output.mkdir()
        command = (WINDOWS_GENERATION_BUILDER, "sdk-generation", self.root, directory,
                   output.name, request.name, hashlib.sha256(payload).hexdigest())
        result = subprocess.run(command, cwd=self.root, capture_output=True, timeout=90)
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn(b"invalid PE image cupidc.exe", result.stderr)
        self.assertEqual((output / "cupidc.exe").read_bytes(), b"malformed PE")
        self.assertFalse((output / "cupidbuild.o").exists())


class SdkGenerationPlanTests(unittest.TestCase):
    def setUp(self):
        checkout = Path(__file__).resolve().parents[1]
        manifest = checkout / "bootstrap/seeds/i386-linux/manifest.json"
        self.plan = _candidate_build_plan(json.loads(manifest.read_bytes())["build_plan"])
        self.compiler, self.peers = _compiler_stage_sources(
            self.plan["sources"], self.plan["links"], ("start",),
        )
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK generation ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.producer_root = self.root / "previous"
        self.producer_root.mkdir()
        self.tools = ("cupidc", "cupidasm", "cupidld", "cupiddis")
        self.producers = {name: self.producer_root / f"{name}.elf" for name in self.tools}
        for name, path in self.producers.items():
            path.write_bytes(name.encode("ascii"))

    def _request(self):
        return _sdk_generation_request(self.producers, self.plan, self.compiler, self.peers)

    def test_request_preserves_compile_groups_and_the_reviewed_link_order(self):
        producer_root, data = self._request()
        self.assertEqual(producer_root, self.producer_root)
        self.assertEqual(data[:8], b"CUPGEN1\n")
        self.assertEqual(data[8:136], b"".join(
            hashlib.sha256(self.producers[name].read_bytes()).digest() for name in self.tools
        ))
        offset = 136

        def word():
            nonlocal offset
            value = struct.unpack_from("<I", data, offset)[0]
            offset += 4
            return value

        def text():
            nonlocal offset
            size = word()
            value = data[offset:offset + size]
            offset += size
            self.assertEqual(value[-1:], b"\0")
            return value[:-1].decode("ascii")

        def group():
            result = []
            for _ in range(word()):
                output = text()
                gnu = word()
                result.append((output, gnu, tuple(text() for _ in range(word()))))
            return result

        self.assertEqual(word(), self.plan["workers"])
        for rows in (self.compiler, None, "cupidc", self.peers, "peers"):
            if rows is None:
                expected = [("start.o", 0, (self.plan["startup"].removeprefix("/"),))]
            elif isinstance(rows, str):
                names = ["cupidc"] if rows == "cupidc" else [
                    name for name in CANDIDATE_TOOL_NAMES if name != "cupidc"
                ]
                expected = [(f"{name}.elf", 0, tuple(f"{role}.o" for role in self.plan["links"][name]))
                            for name in names]
            else:
                expected = [(row["name"] + ".o", int(row["gnu_extensions"]), (row["path"],))
                            for row in rows]
            self.assertEqual(group(), expected)
        self.assertEqual(offset, len(data))

    def test_a_modified_plan_cannot_enter_the_native_scheduler(self):
        self.plan["include_arguments"].reverse()
        with self.assertRaisesRegex(BootstrapError, "requires the checked Linux SDK plan"):
            self._request()
        self.producers["cupidbuild"] = self.producer_root / "cupidbuild.elf"
        runner = Mock(spec=ToolRunner)
        self.assertIsNone(_sdk_generation_worker(runner, self.producers, self.plan))
        runner.run.assert_not_called()

    def test_producers_must_come_from_the_same_generation_directory(self):
        self.producers["cupiddis"] = self.root / "cupiddis.elf"
        with self.assertRaisesRegex(BootstrapError, "must share a stage directory"):
            self._request()

    def test_generation_scheduler_must_come_from_the_same_predecessor(self):
        output = self.root / "stage-three"
        with self.assertRaisesRegex(BootstrapError, "must come from the producer generation"):
            _build_native_sdk_generation(
                Mock(spec=ToolRunner), self.root / "cupidbuild.elf", self.root, output,
                self.producers, self.plan, "stage three", self.compiler, self.peers,
            )
        self.assertFalse(output.with_suffix(".request").exists())

    def test_scheduler_probe_accepts_current_and_legacy_responses(self):
        worker = self.producer_root / "cupidbuild.elf"
        self.producers["cupidbuild"] = worker
        runner = Mock(spec=ToolRunner)
        arguments = ("sdk-generation", "--protocol")
        for status, stdout, stderr, expected in (
            (0, "CUPGEN1\n", "", worker),
            (2, "", "usage: cupidbuild assemble-cupidasm-object --seed-manifest MANIFEST\n", None),
        ):
            with self.subTest(status=status):
                runner.run.return_value = subprocess.CompletedProcess(arguments, status, stdout, stderr)
                self.assertEqual(_sdk_generation_worker(runner, self.producers, self.plan), expected)
                runner.run.assert_called_with(worker, arguments, 30)

    def test_scheduler_probe_reports_failures_and_unknown_protocols(self):
        self.producers["cupidbuild"] = self.producer_root / "cupidbuild.elf"
        runner = Mock(spec=ToolRunner)
        arguments = ("sdk-generation", "--protocol")
        for status, output in ((0, "CUPGEN2\n"), (1, "")):
            runner.run.return_value = subprocess.CompletedProcess(arguments, status, output, "")
            with self.assertRaisesRegex(BootstrapError, "unexpected SDK generation protocol"):
                _sdk_generation_worker(runner, self.producers, self.plan)
        runner.run.side_effect = subprocess.TimeoutExpired(arguments, 30)
        with self.assertRaisesRegex(BootstrapError, "could not check the CupidBuild SDK generation protocol"):
            _sdk_generation_worker(runner, self.producers, self.plan)

    @unittest.skipUnless(GENERATION_BUILDER, "requires a CupidBuild with the Linux SDK scheduler")
    def test_cupidbuild_reports_its_protocol_without_opening_a_workspace(self):
        builder = Path(GENERATION_BUILDER).resolve()
        self.producers["cupidbuild"] = builder
        self.assertEqual(_sdk_generation_worker(ToolRunner(self.root), self.producers, self.plan), builder)
        self.assertEqual(list(self.root.iterdir()), [self.producer_root])

    @unittest.skipUnless(GENERATION_BUILDER or RUNTIME_WORKER, "requires an i386 Linux SDK scheduler")
    def test_worker_rejects_bad_framing_and_producer_drift_before_output(self):
        producer_root, payload = self._request()
        worker = Path(GENERATION_BUILDER or RUNTIME_WORKER).resolve()
        command = "sdk-generation" if GENERATION_BUILDER else "generation"
        output = self.root / "stage-four"
        output.mkdir()
        request_path = self.root / "stage.request"
        worker_word = len(b"CUPGEN1\n") + 32 * len(self.tools)
        zero_workers = payload[:worker_word] + bytes(4) + payload[worker_word + 4:]
        for request, diagnostic in (
            (payload + b"x", "invalid frozen build request"),
            (payload[:-1], "invalid frozen build request"),
            (zero_workers, "invalid frozen build request"),
            (payload[:8] + bytes(32) + payload[40:], "producer digest differs for cupidc.elf"),
        ):
            with self.subTest(diagnostic=diagnostic, length=len(request)):
                request_path.write_bytes(request)
                result = ToolRunner(self.root).run(
                    worker, (command, self.root, producer_root, output.name,
                             request_path.name, hashlib.sha256(request).hexdigest()), 30,
                )
                self.assertEqual(result.returncode, 1, result.stderr)
                self.assertIn(diagnostic, result.stderr)
                self.assertEqual(list(output.iterdir()), [])


@unittest.skipUnless(RUNTIME_WORKER, "requires an i386 Linux SDK worker")
class SdkBundleWorkerTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK bundle ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.worker = Path(RUNTIME_WORKER).resolve()
        self.source = self.root / "source"
        nested = self.source / "contract headers"
        nested.mkdir(parents=True)
        self.empty = nested / "empty.h"
        self.payload = self.source / "data.h"
        self.empty.write_bytes(b"")
        self.payload.write_bytes(bytes(range(256)) * 300)
        self.snapshot = _snapshot_contract_inputs(self.source, (self.payload, self.empty))
        self.request = self.root / "sdk-contracts.request"
        self.bundle = self.root / "sdk-contracts.cupsrc"
        result = self.run_worker(_write_sdk_source_bundle_request(self.root, self.snapshot))
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.digest = result.stdout.removesuffix("\n")
        self.previous = self.bundle.read_bytes(), self.bundle.stat().st_mtime_ns

    def run_worker(self, digest=None):
        if digest is None:
            digest = hashlib.sha256(self.request.read_bytes()).hexdigest()
        return ToolRunner(self.root).run(self.worker, ("bundle", self.root, digest), 120)

    def assert_bundle_preserved(self):
        self.assertEqual((self.bundle.read_bytes(), self.bundle.stat().st_mtime_ns), self.previous)

    def test_matches_the_legacy_bundle_for_nested_empty_and_multichunk_sources(self):
        expected, digest = _write_contract_bundle(self.source, self.root / "legacy", self.snapshot)
        self.assertEqual(self.bundle.read_bytes(), expected.read_bytes())
        self.assertEqual(self.digest, digest)
        result = self.run_worker()
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, self.digest + "\n", ""))
        self.assert_bundle_preserved()
        self.assertCountEqual(self.root.iterdir(), (self.source, self.request, self.bundle, expected))

    def test_captures_checkout_sources_and_rejects_changes_before_publication(self):
        with tempfile.TemporaryDirectory(prefix="cupid SDK checkout ") as temporary:
            checkout = Path(temporary).resolve()
            for path in self.source.iterdir():
                path.replace(checkout / path.name)
            self.source.rmdir()
            digest = hashlib.sha256(self.request.read_bytes()).hexdigest()
            command = ("bundle", self.root, digest, checkout)
            result = ToolRunner(self.root).run(self.worker, command, 120)
            self.assertEqual((result.returncode, result.stdout, result.stderr), (0, self.digest + "\n", ""))
            self.assert_bundle_preserved()

            source = checkout / "data.h"
            source.write_bytes(b"X" + source.read_bytes()[1:])
            result = ToolRunner(self.root).run(self.worker, command, 120)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("cannot capture expected input data.h", result.stderr)
            self.assert_bundle_preserved()

    def test_same_size_content_drift_and_missing_source_keep_the_previous_bundle(self):
        original = self.payload.read_bytes()
        self.payload.write_bytes(b"X" + original[1:])
        result = self.run_worker()
        self.assertIn("cannot capture expected input data.h", result.stderr)
        self.assertNotEqual(result.returncode, 0)
        self.assert_bundle_preserved()
        self.payload.unlink()
        result = self.run_worker()
        self.assertIn("cannot capture expected input data.h", result.stderr)
        self.assertNotEqual(result.returncode, 0)
        self.assert_bundle_preserved()
        self.payload.write_bytes(original)
        result = self.run_worker()
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, self.digest + "\n", ""))
        self.assert_bundle_preserved()

    def test_rejects_a_replaced_request_before_using_it(self):
        digest = hashlib.sha256(self.request.read_bytes()).hexdigest()
        replacement = {self.payload.name: self.snapshot[self.payload.name]}
        self.request.unlink()
        result = self.run_worker(_write_sdk_source_bundle_request(self.root, replacement))
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        self.previous = self.bundle.read_bytes(), self.bundle.stat().st_mtime_ns
        result = self.run_worker(digest)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(result.stdout, "")
        self.assertIn("frozen source bundle request digest changed", result.stderr)
        self.assert_bundle_preserved()

    def test_malformed_request_keeps_the_previous_bundle(self):
        original = self.request.read_bytes()
        first_path_size = struct.unpack_from("<I", original, 12)[0]
        first_row_end = 12 + 4 + first_path_size + 4 + 4 + 32
        for request, diagnostic in (
            (original + b"extra", "request has trailing input"),
            (original[:first_row_end] + original[12:first_row_end], "must be sorted and unique"),
            (original[:12] + struct.pack("<I", 2) + b".." + original[16 + first_path_size:],
             "invalid source path or digest"),
        ):
            with self.subTest(diagnostic=diagnostic):
                self.request.write_bytes(request)
                result = self.run_worker()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn(diagnostic, result.stderr)
                self.assert_bundle_preserved()

    @unittest.skipIf(os.name == "nt", "Windows may restrict symlink creation")
    def test_rejects_a_symlinked_source_directory_even_with_matching_bytes(self):
        original = self.empty.parent
        moved = self.root / "external"
        original.rename(moved)
        original.symlink_to(moved, target_is_directory=True)
        result = self.run_worker()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("cannot capture expected input contract headers/empty.h", result.stderr)
        self.assert_bundle_preserved()


@unittest.skipUnless(RUNTIME_WORKER and REFERENCE_STAGE,
                     "requires an i386 Linux SDK worker and a reference stage")
class SdkRuntimeWorkerTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK runtime ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.contracts = self.root / "contract stage"
        self.contracts.mkdir()
        self.runtime = self.contracts / "cupidc-runtime-contract.elf"
        shutil.copyfile(Path(REFERENCE_STAGE) / self.runtime.name, self.runtime)
        self.output = self.root / "runtime-contract.txt"
        self.missing = self.root / "missing.txt"

    def run_worker(self, digest=None):
        if digest is None:
            digest = hashlib.sha256(self.runtime.read_bytes()).hexdigest()
        return ToolRunner(self.root).run(
            Path(RUNTIME_WORKER).resolve(),
            ("runtime", self.root, self.contracts.name, digest), 120,
        )

    def test_checks_the_actual_runtime_and_retains_no_transaction_files(self):
        result = self.run_worker()
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual(self.output.read_bytes(), b"ok -12 0000002A\n")
        self.assertFalse(self.missing.exists())
        self.assertCountEqual(self.contracts.iterdir(), (self.runtime,))
        self.assertCountEqual(self.root.iterdir(), (self.contracts, self.output))

    def test_rejects_digest_drift_before_the_runtime_can_write(self):
        result = self.run_worker("0" * 64)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("staged runtime digest changed", result.stderr)
        self.assertFalse(self.output.exists())
        self.assertCountEqual(self.contracts.iterdir(), (self.runtime,))

    def test_rejects_different_stdout_at_the_correct_digest(self):
        data = self.runtime.read_bytes()
        self.assertEqual(data.count(b"runtime-ok\n\0"), 1)
        self.runtime.write_bytes(data.replace(b"runtime-ok\n\0", b"runtime-no\n\0"))
        result = self.run_worker()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("runtime output differs from the contract", result.stderr)
        self.assertEqual(self.output.read_bytes(), b"ok -12 0000002A\n")
        self.assertCountEqual(self.contracts.iterdir(), (self.runtime,))

    def test_rejects_present_runtime_fixtures_without_overwriting_them(self):
        for path in (self.missing, self.output):
            with self.subTest(path=path.name):
                path.write_bytes(b"existing fixture")
                result = self.run_worker()
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("fixture must be absent", result.stderr)
                self.assertEqual(path.read_bytes(), b"existing fixture")
                self.assertCountEqual(self.contracts.iterdir(), (self.runtime,))
                path.unlink()


@unittest.skipUnless(RUNTIME_WORKER and BOOTSTRAP_STAGE,
                     "requires an i386 Linux SDK worker and bootstrap stage")
class SdkStageBuildTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK build ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.stage = self.root / "bootstrap stage"
        self.contracts = self.root / "contracts"
        self.stage.mkdir()
        self.contracts.mkdir()
        self.worker = Path(RUNTIME_WORKER).resolve()
        self.runner = ToolRunner(self.root)
        for name in (*sorted(DEPENDENCY_OBJECTS), "cupidc.elf", "cupidld.elf"):
            shutil.copyfile(Path(BOOTSTRAP_STAGE) / name, self.stage / name)

    def prepare_author(self, *, windows=False, source_text=None):
        stage = self.root / "bootstrap/stage-four"
        shutil.copytree(self.stage, stage)
        parser = "contract_parse_internal.o"
        shutil.copyfile(Path(BOOTSTRAP_STAGE) / parser, stage / parser)
        output = self.root / "source/manifest-author-build"
        output.mkdir(parents=True)
        source = self.root / MANIFEST_AUTHOR_SOURCE
        source.parent.mkdir(parents=True)
        if source_text is None:
            source_text = (
                "int cupid_contract_hex_value(unsigned char value);\n"
                "int main(void) { return cupid_contract_hex_value('a') + 32; }\n"
            )
        source.write_text(source_text, encoding="ascii")
        inputs = [source]
        if windows:
            checkout = Path(__file__).resolve().parents[1]
            runtime = checkout / "toolchain/hosted/i386-linux"
            profiles = (
                *sorted((runtime / "include").glob("*.h")), runtime / "runtime.cc",
                checkout / "toolchain/hosted/i386-windows/runtime.cc",
                checkout / "toolchain/path_encoding.h",
            )
            for profile in profiles:
                target = self.root / profile.relative_to(checkout)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(profile, target)
                inputs.append(target)
            startup = Path("toolchain/hosted/i386-windows/tool_start.asm")
            frozen_startup = self.root / "source" / startup
            frozen_startup.parent.mkdir(parents=True)
            shutil.copyfile(checkout / startup, frozen_startup)
            shutil.copyfile(Path(BOOTSTRAP_STAGE) / "cupidasm.elf", stage / "cupidasm.elf")
        bundle, digest = _write_contract_bundle(
            self.root, self.root / "author.cupsrc", _snapshot_contract_inputs(self.root, inputs),
        )
        return stage, output, bundle.name, digest

    def run_author_preparation(self, bundle, digest, *target):
        return self.runner.run(
            self.worker, ("prepare-author", self.root, bundle, digest, *target), 120,
        )

    def test_author_preparation_links_and_reuses_the_linux_image(self):
        _, output, bundle, digest = self.prepare_author()
        object_path = output / "manifest-author-contract.o"
        elf_path = output / "toolchain-manifest-author.elf"
        result = self.run_author_preparation(bundle, digest, "elf32")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertCountEqual(output.iterdir(), [object_path, elf_path])
        _validate_i386_relocatable(object_path)
        expected = {path: (path.read_bytes(), path.stat().st_mtime_ns) for path in (object_path, elf_path)}
        result = self.run_author_preparation(bundle, digest, "elf32")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        for path, receipt in expected.items():
            self.assertEqual((path.read_bytes(), path.stat().st_mtime_ns), receipt)
        _validate_static_i386_elf(elf_path, TARGET_ENTRY)
        self.assertEqual(self.runner.run(elf_path, (), 60).returncode, 42)

    def test_author_preparation_links_pe_and_preserves_it_on_startup_drift(self):
        _, output, bundle, digest = self.prepare_author(windows=True)
        startup = self.root / "source/toolchain/hosted/i386-windows/tool_start.asm"
        contents = startup.read_bytes()
        startup_digest = hashlib.sha256(contents).hexdigest()
        pe_path = output / "toolchain-manifest-author.exe"

        result = self.run_author_preparation(bundle, digest, "pe32", startup_digest, "2")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        _validate_static_i386_pe32(pe_path, int(EXPECTED_WINDOWS_TARGET["entry"]), WINDOWS_TOOL_IMPORTS)
        expected = (pe_path.read_bytes(), pe_path.stat().st_mtime_ns)
        if os.name == "nt":
            self.assertEqual(self.runner.run(pe_path, (), 60).returncode, 42)

        result = self.run_author_preparation(bundle, digest, "pe32", startup_digest, "0")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertIn("invalid bundle path, target or worker count", result.stderr)
        self.assertEqual((pe_path.read_bytes(), pe_path.stat().st_mtime_ns), expected)
        startup.write_bytes(contents + b"\n; changed after capture\n")
        result = self.run_author_preparation(bundle, digest, "pe32", startup_digest, "2")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("frozen Windows startup digest changed", result.stderr)
        self.assertEqual((pe_path.read_bytes(), pe_path.stat().st_mtime_ns), expected)
        startup.write_bytes(contents)
        result = self.run_author_preparation(bundle, digest, "pe32", startup_digest, "1")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual((pe_path.read_bytes(), pe_path.stat().st_mtime_ns), expected)

    def test_author_preparation_captures_windows_startup_from_checkout(self):
        _, output, bundle, digest = self.prepare_author(windows=True)
        logical = Path("toolchain/hosted/i386-windows/tool_start.asm")
        startup = self.root / "source" / logical
        with tempfile.TemporaryDirectory(prefix="cupid SDK checkout ") as temporary:
            checkout = Path(temporary).resolve()
            external = checkout / logical
            external.parent.mkdir(parents=True)
            startup.replace(external)
            original = external.read_bytes()
            startup_digest = hashlib.sha256(original).hexdigest()
            target = ("pe32", startup_digest, "2", checkout)
            result = self.run_author_preparation(bundle, digest, *target)
            self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
            pe_image = output / "toolchain-manifest-author.exe"
            _validate_static_i386_pe32(pe_image, int(EXPECTED_WINDOWS_TARGET["entry"]), WINDOWS_TOOL_IMPORTS)
            previous = (pe_image.read_bytes(), pe_image.stat().st_mtime_ns)
            if os.name == "nt":
                self.assertEqual(self.runner.run(pe_image, (), 60).returncode, 42)

            external.write_bytes(original + b"\n; changed after capture\n")
            result = self.run_author_preparation(bundle, digest, *target)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("frozen Windows startup digest changed", result.stderr)
            self.assertEqual((pe_image.read_bytes(), pe_image.stat().st_mtime_ns), previous)

    def test_author_preparation_rejects_a_changed_bundle_and_missing_stage_parser(self):
        stage, output, bundle, digest = self.prepare_author()
        result = self.run_author_preparation(bundle, "0" * 64, "elf32")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("frozen source bundle digest changed", result.stderr)
        self.assertEqual(list(output.iterdir()), [])
        parser = stage / "contract_parse_internal.o"
        contents = parser.read_bytes()
        parser.unlink()
        result = self.run_author_preparation(bundle, digest, "elf32")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("cannot freeze bootstrap/stage-four/contract_parse_internal.o", result.stderr)
        elf_path = output / "toolchain-manifest-author.elf"
        self.assertFalse(elf_path.exists())
        parser.write_bytes(contents)
        result = self.run_author_preparation(bundle, digest, "elf32")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual(self.runner.run(elf_path, (), 60).returncode, 42)

    def test_manifest_author_runs_with_a_frozen_request_and_preserves_the_last_report(self):
        self.check_manifest_author_run(self.worker)

    @unittest.skipUnless(os.name == "nt" and WINDOWS_AUTHOR_RUNNER, "requires the native Windows author runner")
    def test_windows_manifest_author_runs_with_a_frozen_request_and_preserves_the_last_report(self):
        self.check_manifest_author_run(Path(WINDOWS_AUTHOR_RUNNER).resolve(), windows=True)

    def check_manifest_author_run(self, runner, *, windows=False):
        source = r'''
            typedef struct fixture_file FILE;
            extern FILE *fopen(const char *, const char *);
            extern unsigned int fread(void *, unsigned int, unsigned int, FILE *);
            extern int fclose(FILE *);
            extern int puts(const char *);
            extern int fputs(const char *, FILE *);
            extern FILE *stderr;
            int main(int argc, char **argv) {
                if (argc != 3 || argv[1][0] != 'a') return 1;
                FILE *request = fopen(argv[2], "rb");
                if (!request) return 2;
                char input;
                unsigned int count = fread(&input, 1, 1, request);
                if (fclose(request) || count != 1) return 3;
                if (input == 'N') return 4;
                if (input == 'E') fputs("rejected request\n", stderr);
                return puts("{\"status\":\"pass\"}") < 0;
            }
        '''
        _, output, bundle, digest = self.prepare_author(windows=windows, source_text=source)
        if windows:
            startup = self.root / "source/toolchain/hosted/i386-windows/tool_start.asm"
            target = ("pe32", hashlib.sha256(startup.read_bytes()).hexdigest(), "2")
        else:
            target = ("elf32",)
        prepared = self.run_author_preparation(bundle, digest, *target)
        self.assertEqual((prepared.returncode, prepared.stdout, prepared.stderr), (0, "", ""))
        request = self.root / "toolchain-manifest-author-request.bin"
        publication = self.root / "publication"
        publication.mkdir()
        manifest = publication / "manifest.json"

        request.write_bytes(b"P")
        result = self.runner.run(runner, ("run-author", self.root), 60)
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual(manifest.read_bytes(), b'{"status":"pass"}\n')
        receipt = (manifest.read_bytes(), manifest.stat().st_mtime_ns)

        result = self.runner.run(runner, ("run-author", self.root), 60)
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual((manifest.read_bytes(), manifest.stat().st_mtime_ns), receipt)

        for value in (b"N", b"E"):
            with self.subTest(request=value):
                request.write_bytes(value)
                result = self.runner.run(runner, ("run-author", self.root), 60)
                self.assertEqual((result.returncode, result.stdout), (1, ""))
                self.assertIn("SDK manifest author:", result.stderr)
                self.assertEqual((manifest.read_bytes(), manifest.stat().st_mtime_ns), receipt)

        name = "toolchain-manifest-author.exe" if windows else "toolchain-manifest-author.elf"
        (output / name).write_bytes(b"not an i386 executable")
        result = self.runner.run(runner, ("run-author", self.root), 60)
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("invalid staged i386 author executable", result.stderr)
        self.assertEqual((manifest.read_bytes(), manifest.stat().st_mtime_ns), receipt)
        self.assertEqual(list(publication.iterdir()), [manifest])

    def write_contract_sources(self, root, *, omit=None, runtime_source=None):
        shared = "kernel/lang/as_elf.cc"
        runtime = "toolchain/tests/hosted_i386_runtime_contract.cc"
        sources = [shared, runtime]
        sources.extend(plan.source for plan in CONTRACT_PLANS)
        sources.extend(CONTRACT_MODULES.values())
        inputs = []
        for logical in sources:
            if logical == omit:
                continue
            path = root / logical
            path.parent.mkdir(parents=True, exist_ok=True)
            function = "shared_fixture" if logical == shared else "main"
            if logical in CONTRACT_MODULES.values():
                function = Path(logical).stem
            source = runtime_source if logical == runtime and runtime_source is not None else (
                f"int {function}(void) {{ return 0; }}\n"
            )
            path.write_bytes(source.encode("ascii"))
            inputs.append(path)
        return _snapshot_contract_inputs(root, inputs)

    def make_bundle(self, *, omit=None):
        snapshot = self.write_contract_sources(self.root, omit=omit)
        name = "partial.cupsrc" if omit else "full.cupsrc"
        return _write_contract_bundle(self.root, self.root / name, snapshot)

    def run_build(self, bundle, digest, workers, stage=None):
        return self.runner.run(
            self.worker,
            ("build", self.root, stage or self.stage.name, self.contracts.name,
             bundle.name, digest, workers),
            180,
        )

    def prepare_cohort(self):
        contracts = []
        for stage in ("stage-three", "stage-four"):
            producer = self.root / "bootstrap" / stage
            shutil.copytree(self.stage, producer)
            output = self.root / "source" / f"contract-{stage}"
            output.mkdir(parents=True)
            contracts.append(output)
        for role in TOOL_PUBLIC_NAMES:
            tool = f"{role}.elf"
            path = self.root / "bootstrap/stage-four" / tool
            if not path.exists():
                shutil.copyfile(Path(BOOTSTRAP_STAGE) / tool, path)
        (self.root / "publication").mkdir()
        return contracts

    def run_cohort(self, request_digest, workers="2", *, checkout=None):
        arguments = ("build-cohort", self.root, request_digest, workers)
        return self.runner.run(self.worker, (*arguments, *((checkout,) if checkout else ())), 360)

    def write_cohort_request(self, *, working_runtime=False, checkout=None):
        runtime = '''
            typedef struct fixture_file FILE;
            extern FILE *fopen(const char *, const char *);
            extern int fputs(const char *, FILE *);
            extern int fclose(FILE *);
            extern int puts(const char *);
            int main(int argc, char **argv) {
                FILE *output = argc == 3 ? fopen(argv[1], "wb") : 0;
                if (!output || fputs("ok -12 0000002A\\n", output) < 0 || fclose(output)) return 1;
                return puts("printf-ok 7\\nputs-ok\\nfputs-ok\\nruntime-ok") < 0;
            }
        '''
        snapshot = self.write_contract_sources(
            checkout or (self.root / "source"), runtime_source=runtime if working_runtime else None,
        )
        return _write_sdk_source_bundle_request(self.root, snapshot)

    def test_build_cohort_runs_both_generations_and_checks_the_last_runtime(self):
        stage_three, stage_four = self.prepare_cohort()
        request_digest = self.write_cohort_request(working_runtime=True)
        result = self.run_cohort(request_digest)
        self.assertEqual((result.returncode, result.stderr), (0, ""))
        expected = {"as_elf.o", *(f"{role}-contract.o" for role, _ in CONTRACT_IMAGES),
                    *(f"{role}-contract.o" for role in CONTRACT_MODULES),
                    *(name for _, name in CONTRACT_IMAGES)}
        self.assertEqual({file.name for file in stage_three.iterdir()}, expected)
        self.assertEqual({file.name for file in stage_four.iterdir()}, expected)
        for name in expected:
            self.assertEqual((stage_three / name).read_bytes(), (stage_four / name).read_bytes(), name)
        runtime_bytes = (stage_four / "cupidc-runtime-contract.elf").read_bytes()
        bundle = self.root / "sdk-contracts.cupsrc"
        self.assertEqual(result.stdout.splitlines(), [
            hashlib.sha256(bundle.read_bytes()).hexdigest(),
            hashlib.sha256(runtime_bytes).hexdigest(),
        ])
        self.assertEqual((self.root / "runtime-contract.txt").read_bytes(), b"ok -12 0000002A\n")
        staged = {name: stage_four / name for _, name in CONTRACT_IMAGES}
        staged.update({
            name: self.root / "bootstrap/stage-four" / f"{role}.elf"
            for role, name in TOOL_PUBLIC_NAMES.items()
        })
        publication = self.root / "publication"
        self.assertEqual({file.name for file in publication.iterdir()}, staged.keys())
        for name, source in staged.items():
            self.assertEqual((publication / name).read_bytes(), source.read_bytes(), name)

    def test_build_cohort_uses_checkout_and_rejects_drift_before_compiling(self):
        stage_three, stage_four = self.prepare_cohort()
        with tempfile.TemporaryDirectory(prefix="cupid SDK checkout ") as temporary:
            checkout = Path(temporary).resolve()
            digest = self.write_cohort_request(working_runtime=True, checkout=checkout)
            source = checkout / "kernel/lang/as_elf.cc"
            original = source.read_bytes()
            source.write_bytes(b"changed after capture")
            result = self.run_cohort(digest, checkout=checkout)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("cannot capture expected input kernel/lang/as_elf.cc", result.stderr)
            for output in (stage_three, stage_four, self.root / "publication"):
                self.assertEqual(list(output.iterdir()), [])

            source.write_bytes(original)
            result = self.run_cohort(digest, checkout=checkout)
            self.assertEqual((result.returncode, result.stderr), (0, ""))
            self.assertEqual(
                (stage_three / "core-contract.elf").read_bytes(),
                (stage_four / "core-contract.elf").read_bytes(),
            )
            self.assertFalse((self.root / "source/kernel").exists())

    def test_build_cohort_checks_sources_before_starting_a_generation(self):
        stage_three, stage_four = self.prepare_cohort()
        request_digest = self.write_cohort_request()
        (self.root / "source/kernel/lang/as_elf.cc").write_bytes(b"changed after capture")
        result = self.run_cohort(request_digest)
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("cannot capture expected input kernel/lang/as_elf.cc", result.stderr)
        self.assertFalse((self.root / "sdk-contracts.cupsrc").exists())
        for output in (stage_three, stage_four, self.root / "publication"):
            self.assertEqual(list(output.iterdir()), [])

    def test_build_cohort_stops_after_a_failed_generation(self):
        stage_three, stage_four = self.prepare_cohort()
        (self.root / "bootstrap/stage-four/cupidc.elf").unlink()
        result = self.run_cohort(self.write_cohort_request())
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("SDK cohort: could not build bootstrap/stage-four", result.stderr)
        self.assertTrue((stage_three / "cupidc-runtime-contract.elf").is_file())
        self.assertEqual(list(stage_four.iterdir()), [])
        self.assertFalse((self.root / "runtime-contract.txt").exists())
        self.assertEqual(list((self.root / "publication").iterdir()), [])

    def test_build_cohort_withholds_the_digest_if_staging_fails(self):
        self.prepare_cohort()
        publication = self.root / "publication"
        existing = publication / "core-contract.elf"
        existing.write_bytes(b"previous stage")
        result = self.run_cohort(self.write_cohort_request(working_runtime=True))
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("staging requires an empty private publication directory", result.stderr)
        self.assertEqual((self.root / "runtime-contract.txt").read_bytes(), b"ok -12 0000002A\n")
        self.assertEqual(list(publication.iterdir()), [existing])
        self.assertEqual(existing.read_bytes(), b"previous stage")

    def test_build_cohort_withholds_the_digest_if_the_runtime_check_fails(self):
        stage_three, stage_four = self.prepare_cohort()
        result = self.run_cohort(self.write_cohort_request())
        self.assertEqual((result.returncode, result.stdout), (1, ""))
        self.assertIn("the runtime output differs from the contract", result.stderr)
        self.assertEqual(list((self.root / "publication").iterdir()), [])
        for stage in (stage_three, stage_four):
            self.assertTrue((stage / "cupidc-runtime-contract.elf").is_file())

    def test_invalid_paths_and_worker_counts_leave_the_stage_empty(self):
        bundle, digest = self.make_bundle()
        for workers in ("", "0", "9", "02", "two"):
            with self.subTest(workers=workers):
                result = self.run_build(bundle, digest, workers)
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn("invalid relative path or worker count", result.stderr)
        result = self.run_build(bundle, digest, "2", stage="../bootstrap")
        self.assertEqual(result.returncode, 2, result.stderr)
        self.assertEqual(list(self.contracts.iterdir()), [])

    def test_bundle_mismatch_stops_before_the_first_object(self):
        bundle, _ = self.make_bundle()
        result = self.run_build(bundle, "0" * 64, "2")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("frozen source bundle digest changed", result.stderr)
        self.assertEqual(list(self.contracts.iterdir()), [])

    def test_failed_ordinary_compile_drains_workers_and_can_be_retried(self):
        bundle, digest = self.make_bundle(omit="toolchain/tests/core_contract.cc")
        result = self.run_build(bundle, digest, "2")
        self.assertEqual(result.returncode, 1, result.stderr)
        self.assertIn("core_contract.cc", result.stderr)
        shared = self.contracts / "as_elf.o"
        original = shared.read_bytes(), shared.stat().st_mtime_ns
        self.assertFalse((self.contracts / "cupidc-object-contract.o").exists())
        self.assertFalse((self.contracts / "runtime-contract.o").exists())
        self.assertTrue(all(path.suffix == ".o" for path in self.contracts.iterdir()))

        bundle, digest = self.make_bundle()
        result = self.run_build(bundle, digest, "2")
        self.assertEqual((result.returncode, result.stdout, result.stderr), (0, "", ""))
        self.assertEqual((shared.read_bytes(), shared.stat().st_mtime_ns), original)
        objects = {shared.name, *(f"{role}-contract.o" for role, _ in CONTRACT_IMAGES),
                   *(f"{role}-contract.o" for role in CONTRACT_MODULES)}
        images = {name for _, name in CONTRACT_IMAGES}
        self.assertEqual({path.name for path in self.contracts.iterdir()}, objects | images)
        for name in objects:
            _validate_i386_relocatable(self.contracts / name)
        for name in images:
            _validate_static_i386_elf(self.contracts / name, TARGET_ENTRY)


@unittest.skipUnless(WORKER and BOOTSTRAP_STAGE and REFERENCE_STAGE,
                     "requires a Cupid-built SDK worker and a reference stage")
class SdkStageLinkTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="cupid SDK stage ")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.stage = self.root / "bootstrap stage"
        self.contracts = self.root / "contracts"
        self.stage.mkdir()
        self.contracts.mkdir()
        self.reference = Path(REFERENCE_STAGE)
        self.worker = Path(WORKER).resolve()

    def copy_inputs(self, *, all_roles=False):
        stage_names = DEPENDENCY_OBJECTS if all_roles else {"start.o", "ctool_host.o", "ctool.o", "runtime.o"}
        for name in (*sorted(stage_names), LINKER):
            shutil.copyfile(Path(BOOTSTRAP_STAGE) / name, self.stage / name)
        for path in sorted(self.reference.glob("*.o")):
            if all_roles or path.name == "core-contract.o":
                shutil.copyfile(path, self.contracts / path.name)

    def run_worker(self, role, stage=None):
        return subprocess.run(
            [self.worker, self.root, stage or self.stage.name, self.contracts.name, role],
            capture_output=True, text=True, timeout=380,
        )

    def assert_success(self, result):
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertEqual(result.stderr, "")

    def prepare_compile(self):
        shutil.copy(Path(BOOTSTRAP_STAGE) / COMPILER, self.stage / COMPILER)
        source = self.root / "toolchain/tests/core_contract.cc"
        source.parent.mkdir(parents=True)
        header = source.with_name("contract_value.h")
        header.write_bytes(b"#define CONTRACT_VALUE 37\n")
        source.write_bytes(b'#include "contract_value.h"\nint result(void) { return CONTRACT_VALUE; }\n')
        snapshot = _snapshot_contract_inputs(self.root, (source, header))
        return _write_contract_bundle(self.root, self.root / "sources.cupsrc", snapshot)

    def run_compile(self, bundle, digest):
        return subprocess.run(
            [self.worker, "compile", self.root, self.stage.name, self.contracts.name,
             bundle.name, digest, "core"],
            capture_output=True, text=True, timeout=120,
        )

    def test_compile_uses_the_frozen_source_and_preserves_equal_output(self):
        bundle, digest = self.prepare_compile()
        direct = subprocess.run(
            [self.stage / COMPILER, "--root", self.root, "-c", "/toolchain/tests/core_contract.cc",
             "-I", "/toolchain", "--include-angle", "/toolchain/hosted/i386-linux/include",
             "-o", "/direct.o"],
            capture_output=True, text=True, timeout=120,
        )
        self.assert_success(direct)
        (self.root / "toolchain/tests/contract_value.h").write_bytes(b"#error live source was read\n")
        self.assert_success(self.run_compile(bundle, digest))
        output = self.contracts / "core-contract.o"
        _validate_i386_relocatable(output)
        previous = output.read_bytes(), output.stat().st_mtime_ns
        self.assertEqual(previous[0], (self.root / "direct.o").read_bytes())
        self.assert_success(self.run_compile(bundle, digest))
        self.assertEqual((output.read_bytes(), output.stat().st_mtime_ns), previous)

    def test_bad_bundles_keep_the_previous_object(self):
        bundle, digest = self.prepare_compile()
        self.assert_success(self.run_compile(bundle, digest))
        output = self.contracts / "core-contract.o"
        previous = output.read_bytes(), output.stat().st_mtime_ns
        invalid = b"not a source bundle"
        bundle.write_bytes(invalid)
        for bundle_digest, message in (
            (digest, "frozen source bundle digest changed"),
            (hashlib.sha256(invalid).hexdigest(), "invalid or unreadable CUPSRC1"),
        ):
            with self.subTest(message=message):
                result = self.run_compile(bundle, bundle_digest)
                self.assertEqual(result.returncode, 1)
                self.assertIn(message, result.stderr)
                self.assertEqual((output.read_bytes(), output.stat().st_mtime_ns), previous)

    def test_links_all_contract_images_with_the_same_order_and_bytes(self):
        self.copy_inputs(all_roles=True)
        for role, name in CONTRACT_IMAGES:
            with self.subTest(role=role):
                self.assert_success(self.run_worker(role))
                output = self.contracts / name
                _validate_static_i386_elf(output, TARGET_ENTRY)
                self.assertEqual(output.read_bytes(), (self.reference / name).read_bytes())

    def test_each_split_contract_requires_its_own_modules(self):
        self.copy_inputs(all_roles=True)
        for role in ("cupiddis", "cupidc-object"):
            for module in CONTRACT_MODULES:
                if not module.startswith(role + "-"):
                    continue
                with self.subTest(module=module):
                    path = self.contracts / f"{module}-contract.o"
                    path.unlink()
                    result = self.run_worker(role)
                    self.assertEqual(result.returncode, 1)
                    self.assertIn(path.name, result.stderr)
                    self.assertFalse((self.contracts / f"{role}-contract.elf").exists())
                    shutil.copyfile(self.reference / path.name, path)
            self.assert_success(self.run_worker(role))

    def test_missing_shared_input_keeps_previous_image_and_allows_recovery(self):
        self.copy_inputs()
        self.assert_success(self.run_worker("core"))
        output = self.contracts / "core-contract.elf"
        previous = output.read_bytes(), output.stat().st_mtime_ns
        shared_object = self.stage / "ctool.o"
        shared_object.unlink()

        result = self.run_worker("core")
        self.assertEqual(result.returncode, 1)
        self.assertIn("cannot freeze bootstrap stage/ctool.o", result.stderr)
        self.assertEqual((output.read_bytes(), output.stat().st_mtime_ns), previous)

        shutil.copyfile(Path(BOOTSTRAP_STAGE) / shared_object.name, shared_object)
        self.assert_success(self.run_worker("core"))
        self.assertEqual((output.read_bytes(), output.stat().st_mtime_ns), previous)

    def test_failed_link_keeps_previous_image(self):
        self.copy_inputs()
        self.assert_success(self.run_worker("core"))
        output = self.contracts / "core-contract.elf"
        previous = output.read_bytes(), output.stat().st_mtime_ns
        shutil.copyfile(self.stage / "start.o", self.contracts / "core-contract.o")

        result = self.run_worker("core")
        self.assertEqual(result.returncode, 1)
        self.assertIn("CupidLD found multiple strong definitions", result.stderr)
        self.assertEqual((output.read_bytes(), output.stat().st_mtime_ns), previous)

    def test_rejects_a_non_relocatable_input_before_linking(self):
        self.copy_inputs()
        (self.contracts / "core-contract.o").write_bytes((Path(BOOTSTRAP_STAGE) / LINKER).read_bytes())
        result = self.run_worker("core")
        self.assertEqual(result.returncode, 1)
        self.assertIn("invalid staged input contracts/core-contract.o", result.stderr)
        self.assertFalse((self.contracts / "core-contract.elf").exists())

    def test_rejects_unknown_roles_and_parent_paths_before_opening_output(self):
        result = self.run_worker("not-a-contract")
        self.assertEqual(result.returncode, 2)
        self.assertIn("unknown role", result.stderr)

        result = self.run_worker("core", stage="../bootstrap")
        self.assertEqual(result.returncode, 2)
        self.assertIn("invalid relative stage directory", result.stderr)
        self.assertEqual(list(self.contracts.iterdir()), [])
