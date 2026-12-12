import hashlib
import json
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.checkout import source_file


REPO_ROOT = Path(__file__).resolve().parents[1]
SOURCE = REPO_ROOT / "toolchain/tests/bootstrap/artifact_size_policy_contract.cc"
MAGIC = b"CUPSIZE2"
LEGACY_FIXTURES = Path(__file__).resolve().parent / "fixtures"
MANIFEST_PATH = "bootstrap/seeds/i386-linux/manifest.json"
WINDOWS_MANIFEST_PATH = "bootstrap/seeds/i386-windows/manifest.json"
SOURCE_REVISION = "1" * 40
SOURCE_SNAPSHOT = "2" * 64
SEED_TOOLS = (
    ("cupidasm", "CupidASM", 101),
    ("cupidbuild", "CupidBuild", 102),
    ("cupidc", "CupidC", 103),
    ("cupiddis", "CupidDis", 104),
    ("cupidld", "CupidLD", 105),
    ("cupidobj", "CupidObj", 106),
)
FIXED_ARTIFACTS = (
    ("boot/boot.bin", "CupidASM", 10),
    ("bootstrap/seeds/i386-windows/cupidasm.exe", "CupidASM", 51),
    ("bootstrap/seeds/i386-windows/cupidbuild.exe", "CupidBuild", 52),
    ("bootstrap/seeds/i386-windows/cupidc.exe", "CupidC", 53),
    ("bootstrap/seeds/i386-windows/cupiddis.exe", "CupidDis", 54),
    ("bootstrap/seeds/i386-windows/cupidld.exe", "CupidLD", 55),
    ("bootstrap/seeds/i386-windows/cupidobj.exe", "CupidObj", 56),
    ("kernel/kernel.bin", "CupidObj", 20),
    ("kernel/kernel.elf", "CupidLD", 30),
    ("kernel/kernel.elf.pass1", "CupidLD", 40),
)
SUCCESS_REPORT = (
    '{"artifact_count":16,'
    '"schema":"cupid.artifact-size-verification.v1",'
    '"total_exact_bytes":1042}\n'
)


def _host_compiler():
    configured = os.environ.get("CC")
    candidates = [configured] if configured else []
    candidates += ["clang", "gcc", "cc"]
    for candidate in candidates:
        if candidate and shutil.which(candidate):
            return candidate
    raise unittest.SkipTest("a hosted C compiler is required")


def _build_contract(build):
    suffix = ".exe" if os.name == "nt" else ""
    output = build / ("artifact-size-policy-contract" + suffix)
    shared = source_file(REPO_ROOT, "toolchain/shared/artifact_size_policy.cc").parent
    command = [
        _host_compiler(),
        "-I", str(shared),
        "-std=c11",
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
        "-D_CRT_SECURE_NO_WARNINGS",
        "-x",
        "c",
        str(SOURCE),
        str(shared / "artifact_size_policy.cc"),
        str(shared / "contract_parse_internal.cc"),
        "-o",
        str(output),
    ]
    result = subprocess.run(
        command,
        cwd=REPO_ROOT,
        text=True,
        capture_output=True,
        timeout=60,
    )
    if result.returncode != 0:
        raise AssertionError(
            "artifact-size contract hosted build failed\n"
            + result.stdout
            + result.stderr
        )
    return output


def _json_bytes(value):
    return json.dumps(
        value,
        ensure_ascii=False,
        separators=(",", ":"),
        sort_keys=True,
    ).encode("utf-8")


def _manifest():
    return {
        "artifacts": [
            {
                "file": f"{name}.elf",
                "name": name,
                "producer": name in {"cupidasm", "cupidc", "cupidld"},
                "sha256": hashlib.sha256(name.encode("ascii")).hexdigest(),
                "size": size,
            }
            for name, _owner, size in SEED_TOOLS
        ],
        "build_plan": {
            "ignored": [None, True, False, -3, 1.25, {"nested": "value"}]
        },
        "provenance": {
            "artifact_generation": "paired-stage-four-six-tool",
            "fixed_point_command": "make bootstrap-from-seed",
            "fixed_point_result": "pass",
            "parent_seed_manifest_sha256": (
                "a11c8af08eb1170d040dc6b361c30df321c088fcb4ae5becd6c2864995380622"
            ),
            "parent_seed_source_revision": (
                "83d00ce70e5607dc5c011bb97c6478121f24a21c"
            ),
            "producer_lineage": {
                "assembly": "stage-three CupidASM from the checked-seed bootstrap",
                "c": "stage-three CupidC from the checked-seed bootstrap",
                "link": "stage-three CupidLD from the checked-seed bootstrap",
            },
            "seed_generation": "stage-four",
            "source_input_count": 59,
            "source_revision": SOURCE_REVISION,
            "source_snapshot_sha256": SOURCE_SNAPSHOT,
        },
        "schema": "cupid.bootstrap-seed.v2",
        "target": {"architecture": "i386", "format": "elf32"},
    }


def _windows_manifest(parent_manifest_sha256):
    return {
        "artifacts": [
            {
                "file": f"{name}.exe",
                "name": name,
                "producer": name in {"cupidasm", "cupidc", "cupidld"},
                "sha256": hashlib.sha256(name.encode("ascii")).hexdigest(),
                "size": size,
            }
            for name, _owner, size in SEED_TOOLS
            for fixed_path, _fixed_owner, fixed_size in FIXED_ARTIFACTS
            if fixed_path.endswith(f"/{name}.exe")
            for size in (fixed_size,)
        ],
        "provenance": {
            "artifact_generation": "paired-stage-four-six-tool-native-windows",
            "fixed_point_command": "make bootstrap-windows-from-seed",
            "fixed_point_result": "pass",
            "linux_candidate_build_plan_sha256": (
                "52dd857bcb74e079e7e2eec45eaa90a0a0838ad2f4e817bebc35c9904efbecbd"
            ),
            "native_build_plan_sha256": (
                "f9dce66230a693de9d9d0e60127a4a6c44ea465989f381c995086bfe723cff14"
            ),
            "parent_execution_seed_manifest_sha256": (
                "f5124cbddbeb55a61ce2f8ae93923daae512d6fec6732a532b1e8f0d15bed590"
            ),
            "parent_execution_seed_source_revision": (
                "83d00ce70e5607dc5c011bb97c6478121f24a21c"
            ),
            "parent_plan_seed_manifest_sha256": (
                "a11c8af08eb1170d040dc6b361c30df321c088fcb4ae5becd6c2864995380622"
            ),
            "parent_plan_seed_source_revision": (
                "83d00ce70e5607dc5c011bb97c6478121f24a21c"
            ),
            "plan_seed_manifest_sha256": parent_manifest_sha256,
            "producer_lineage": {
                "assembly": (
                    "native stage-three CupidASM from the checked i386 "
                    "Windows bootstrap"
                ),
                "c": (
                    "native stage-three CupidC from the checked i386 "
                    "Windows bootstrap"
                ),
                "link": (
                    "native stage-three CupidLD from the checked i386 "
                    "Windows bootstrap"
                ),
            },
            "source_input_count": 59,
            "source_revision": SOURCE_REVISION,
            "source_snapshot_sha256": SOURCE_SNAPSHOT,
        },
        "schema": "cupid.execution-seed.v2",
        "target": {
            "abi": "windows-stdcall-imports",
            "architecture": "i386",
            "byte_order": "little",
            "entry": 4198400,
            "linkage": "kernel32-imports",
            "operating_system": "windows",
            "pe_class": 32,
        },
    }


def _windows_observations(windows_manifest):
    return [
        (
            f"bootstrap/seeds/i386-windows/{artifact['file']}",
            1,
            artifact["size"],
            artifact["sha256"],
        )
        for artifact in windows_manifest["artifacts"]
    ]


def _policy(manifest_path=MANIFEST_PATH):
    parent = manifest_path.rsplit("/", 1)[0] if "/" in manifest_path else ""
    artifacts = [
        {
            "exact_bytes": size,
            "path": path,
            "producer": owner,
            "reason": "Reviewed exact output.",
        }
        for path, owner, size in FIXED_ARTIFACTS
    ]
    artifacts += [
        {
            "exact_bytes": size,
            "path": f"{parent + '/' if parent else ''}{name}.elf",
            "producer": owner,
            "reason": "Reviewed seed output.",
        }
        for name, owner, size in SEED_TOOLS
    ]
    artifacts.sort(key=lambda entry: entry["path"])
    return {
        "artifacts": artifacts,
        "schema": "cupid.artifact-size-policy.v1",
    }


def _observations(policy):
    return [
        (entry["path"], 1, entry["exact_bytes"])
        for entry in policy["artifacts"]
    ]


def _append_bytes(payload, value):
    payload.extend(struct.pack("<I", len(value)))
    payload.extend(value)


def _request(
    *,
    policy=None,
    policy_bytes=None,
    manifest_path=MANIFEST_PATH,
    manifest=None,
    manifest_bytes=None,
    linux_manifest_digest=None,
    windows_manifest_path=WINDOWS_MANIFEST_PATH,
    windows_manifest=None,
    windows_manifest_bytes=None,
    windows_observations=None,
    observations=None,
    trailing=b"",
):
    if policy is None:
        policy = _policy(manifest_path)
    if manifest is None:
        manifest = _manifest()
    if observations is None:
        observations = _observations(policy)
    if policy_bytes is None:
        policy_bytes = _json_bytes(policy)
    if manifest_bytes is None:
        manifest_bytes = _json_bytes(manifest)
    if linux_manifest_digest is None:
        linux_manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
    if windows_manifest is None:
        windows_manifest = _windows_manifest(linux_manifest_digest)
    if windows_observations is None:
        windows_observations = _windows_observations(windows_manifest)
    if windows_manifest_bytes is None:
        windows_manifest_bytes = _json_bytes(windows_manifest)
    payload = bytearray(MAGIC)
    _append_bytes(payload, policy_bytes)
    _append_bytes(payload, manifest_path.encode("utf-8"))
    _append_bytes(payload, manifest_bytes)
    _append_bytes(payload, linux_manifest_digest.encode("ascii"))
    _append_bytes(payload, windows_manifest_path.encode("utf-8"))
    _append_bytes(payload, windows_manifest_bytes)
    payload.extend(struct.pack("<I", len(windows_observations)))
    for path, kind, size, digest in windows_observations:
        _append_bytes(payload, path.encode("utf-8"))
        payload.extend(struct.pack("<I", kind))
        payload.extend(struct.pack("<Q", size))
        _append_bytes(payload, digest.encode("ascii"))
    payload.extend(struct.pack("<I", len(observations)))
    for path, kind, size in observations:
        _append_bytes(payload, path.encode("utf-8"))
        payload.extend(struct.pack("<I", kind))
        payload.extend(struct.pack("<Q", size))
    payload.extend(trailing)
    return bytes(payload)


class ArtifactSizePolicyContractTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.contract_build = tempfile.TemporaryDirectory(
            prefix=".artifact-size-contract-", dir=REPO_ROOT
        )
        cls.contract = _build_contract(Path(cls.contract_build.name))

    @classmethod
    def tearDownClass(cls):
        cls.contract_build.cleanup()

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.request_path = Path(self.temporary.name) / "request.bin"

    def tearDown(self):
        self.temporary.cleanup()

    def run_request(self, payload):
        self.request_path.write_bytes(payload)
        return subprocess.run(
            [self.contract, "check", self.request_path],
            cwd=REPO_ROOT,
            text=True,
            capture_output=True,
            timeout=10,
        )

    def assert_contract_failure(self, payload):
        result = self.run_request(payload)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertTrue(
            result.stderr.startswith("Cupid artifact-size contract failed:"),
            result.stderr,
        )

    def test_valid_snapshot_emits_canonical_report(self):
        result = self.run_request(_request())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, SUCCESS_REPORT)
        self.assertEqual(result.stderr, "")

    def test_report_is_deterministic(self):
        first = self.run_request(_request())
        second = self.run_request(_request())
        self.assertEqual(first.returncode, 0, first.stderr)
        self.assertEqual(second.returncode, 0, second.stderr)
        self.assertEqual(first.stdout, SUCCESS_REPORT)
        self.assertEqual(second.stdout, first.stdout)

    def promoted_request(self, mutate=None):
        # CUPSIZE2 retains its reviewed historical parent boundary.
        manifest = json.loads((LEGACY_FIXTURES / "artifact-policy-legacy-linux.json").read_bytes())
        windows = json.loads((LEGACY_FIXTURES / "artifact-policy-legacy-windows.json").read_bytes())
        if mutate is not None:
            mutate(manifest, windows)
        windows["provenance"]["plan_seed_manifest_sha256"] = hashlib.sha256(
            _json_bytes(manifest)
        ).hexdigest()
        policy = _policy()
        sizes = {
            f"bootstrap/seeds/{host}/{artifact['file']}": artifact["size"]
            for host, selected in (("i386-linux", manifest), ("i386-windows", windows))
            for artifact in selected["artifacts"]
        }
        for entry in policy["artifacts"]:
            if entry["path"] in sizes:
                entry["exact_bytes"] = sizes[entry["path"]]
        return _request(policy=policy, manifest=manifest, windows_manifest=windows)

    def test_reviewed_legacy_seed_pair_is_accepted(self):
        result = self.run_request(self.promoted_request())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)

    def test_reviewed_legacy_seed_pair_requires_each_qualified_parent_field(self):
        fields = (
            (0, "parent_seed_source_revision"),
            (0, "parent_seed_manifest_sha256"),
            (1, "parent_execution_seed_source_revision"),
            (1, "parent_execution_seed_manifest_sha256"),
            (1, "parent_plan_seed_source_revision"),
            (1, "parent_plan_seed_manifest_sha256"),
        )
        for side, key in fields:
            for replacement in ("0", "a"):
                with self.subTest(side=side, key=key, replacement=replacement):
                    def mutate(manifest, windows):
                        provenance = (manifest, windows)[side]["provenance"]
                        changed = replacement * len(provenance[key])
                        self.assertNotEqual(provenance[key], changed)
                        provenance[key] = changed
                    self.assert_contract_failure(self.promoted_request(mutate))
                    restored = self.run_request(self.promoted_request())
                    self.assertEqual(restored.returncode, 0, restored.stderr)

    def test_reviewed_legacy_seed_pair_rejects_unknown_counts_and_mixed_plans(self):
        for count in (78, 98, 100):
            with self.subTest(count=count):
                def mutate(manifest, windows):
                    manifest["provenance"]["source_input_count"] = count
                    windows["provenance"]["source_input_count"] = count
                self.assert_contract_failure(self.promoted_request(mutate))
        for key in ("linux_candidate_build_plan_sha256", "native_build_plan_sha256"):
            for replacement in ("0" * 64, "9e16b501a87c06ba6ae45d50a349dc96a03294e2ddd6769c57ec42a79eac08e5"):
                with self.subTest(key=key, replacement=replacement):
                    def mutate(manifest, windows):
                        self.assertNotEqual(windows["provenance"][key], replacement)
                        windows["provenance"][key] = replacement
                    self.assert_contract_failure(self.promoted_request(mutate))
        restored = self.run_request(self.promoted_request())
        self.assertEqual(restored.returncode, 0, restored.stderr)

    def test_legacy_policy_rejects_new_parent_and_recovers(self):
        def select_new_parent(manifest, windows):
            revision = "1d852023df98c03481c4b3979dccb398288b7115"
            linux_digest = "9cae50a046fb1cb22b9dba6276201ec683070be192b2376e3fa0ff555734bab8"
            windows_digest = "e1eabbcfd8c1b53c5976ed98d3116804532d5e761c41f0d00d998d499489e471"
            manifest["provenance"].update(
                parent_seed_source_revision=revision,
                parent_seed_manifest_sha256=linux_digest,
            )
            windows["provenance"].update(
                parent_execution_seed_source_revision=revision,
                parent_execution_seed_manifest_sha256=windows_digest,
                parent_plan_seed_source_revision=revision,
                parent_plan_seed_manifest_sha256=linux_digest,
            )

        rejected = self.run_request(self.promoted_request(select_new_parent))
        self.assertEqual(rejected.returncode, 1, rejected.stdout + rejected.stderr)
        self.assertEqual(rejected.stdout, "")
        self.assertIn("seed manifest parent provenance differs", rejected.stderr)
        restored = self.run_request(self.promoted_request())
        self.assertEqual(restored.returncode, 0, restored.stderr)
        self.assertEqual(json.loads(restored.stdout)["artifact_count"], 16)

    def next_parent_request(self, *, long_paths, mutate=None):
        from tests.test_seed_manifest import next_parent_manifest
        def select(manifest, windows):
            manifest.clear()
            manifest.update(next_parent_manifest(1, long_paths=long_paths))
            windows.clear()
            windows.update(next_parent_manifest(2, long_paths=long_paths))
            if mutate is not None:
                mutate(manifest, windows)
        return self.promoted_request(select)

    def user_compile_parent_request(self, *, long_paths, mutate=None):
        from tests.test_seed_manifest import user_compile_parent_manifest
        def select(manifest, windows):
            manifest.clear()
            manifest.update(user_compile_parent_manifest(1, long_paths=long_paths))
            windows.clear()
            windows.update(user_compile_parent_manifest(2, long_paths=long_paths))
            if mutate is not None:
                mutate(manifest, windows)
        return self.promoted_request(select)

    def user_link_alias_request(self, *, long_paths, mutate=None):
        from tests.test_seed_manifest import user_link_alias_manifest
        def select(manifest, windows):
            manifest.clear()
            manifest.update(user_link_alias_manifest(1, long_paths=long_paths))
            windows.clear()
            windows.update(user_link_alias_manifest(2, long_paths=long_paths))
            if mutate is not None:
                mutate(manifest, windows)
        return self.promoted_request(select)

    def test_user_link_alias_profiles_bind_count_plan_and_current_parent(self):
        from tests.test_seed_manifest import next_parent_manifest, user_link_alias_manifest
        for long_paths in (False, True):
            valid = self.user_link_alias_request(long_paths=long_paths)
            result = self.run_request(valid)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
            for side in (0, 1):
                for count in (75, 79, True, 77.0, 78.0, 77 if long_paths else 78):
                    def change(manifest, windows):
                        (manifest, windows)[side]["provenance"]["source_input_count"] = count
                    self.assert_contract_failure(self.user_link_alias_request(long_paths=long_paths, mutate=change))
                def previous_parent(manifest, windows):
                    for field, original in next_parent_manifest(side + 1, long_paths=long_paths)["provenance"].items():
                        if field.startswith("parent_"):
                            (manifest, windows)[side]["provenance"][field] = original
                self.assert_contract_failure(self.user_link_alias_request(long_paths=long_paths, mutate=previous_parent))
            for digest in ("0" * 64,
                           user_link_alias_manifest(2, long_paths=not long_paths)["provenance"]["native_build_plan_sha256"]):
                def change(manifest, windows):
                    windows["provenance"]["native_build_plan_sha256"] = digest
                self.assert_contract_failure(self.user_link_alias_request(long_paths=long_paths, mutate=change))
            def historical_long_plan(manifest, windows):
                windows["provenance"]["native_build_plan_sha256"] = (
                    "5647e926c96a50be0d5c7089a04ac3259e5e8c00ad9a32b50d0a78f11c16e3cc")
            historical = self.user_link_alias_request(long_paths=long_paths, mutate=historical_long_plan)
            if long_paths:
                self.assert_contract_failure(historical)
            else:
                # This is the complete historical 77-input long profile.
                self.assertEqual(self.run_request(historical).returncode, 0)
            self.assertEqual(self.run_request(valid).returncode, 0)

    def test_user_compile_parent_profiles_reject_mixed_release_tuples(self):
        from tests.test_seed_manifest import user_compile_parent_manifest, next_parent_manifest
        for long_paths in (False, True):
            valid = self.user_compile_parent_request(long_paths=long_paths)
            result = self.run_request(valid)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
            for side, fmt in enumerate((1, 2)):
                previous = next_parent_manifest(fmt, long_paths=long_paths)["provenance"]
                for field, original in user_compile_parent_manifest(fmt, long_paths=long_paths)["provenance"].items():
                    if not field.startswith("parent_"):
                        continue
                    for replacement in ("0" * len(original), previous[field]):
                        def change(manifest, windows):
                            (manifest, windows)[side]["provenance"][field] = replacement
                        self.assert_contract_failure(self.user_compile_parent_request(
                            long_paths=long_paths, mutate=change))
            for role in ("execution", "plan"):
                def previous_role(manifest, windows):
                    for field, original in next_parent_manifest(2, long_paths=long_paths)["provenance"].items():
                        if field.startswith("parent_" + role + "_"):
                            windows["provenance"][field] = original
                self.assert_contract_failure(self.user_compile_parent_request(
                    long_paths=long_paths, mutate=previous_role))
            self.assertEqual(self.run_request(valid).returncode, 0)

    def test_next_parent_profiles_accept_and_reject_mixed_release_tuples(self):
        from tests.test_seed_manifest import next_parent_manifest, default_parent_manifest, long_path_manifest
        for long_paths in (False, True):
            valid = self.next_parent_request(long_paths=long_paths)
            result = self.run_request(valid)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
            previous = long_path_manifest if long_paths else default_parent_manifest
            for side, fmt in enumerate((1, 2)):
                for field, original in next_parent_manifest(fmt, long_paths=long_paths)["provenance"].items():
                    if not field.startswith("parent_"):
                        continue
                    for changed in ("0" * len(original), previous(fmt)["provenance"][field]):
                        def change(manifest, windows):
                            (manifest, windows)[side]["provenance"][field] = changed
                        self.assert_contract_failure(self.next_parent_request(
                            long_paths=long_paths, mutate=change))
            for role in ("execution", "plan"):
                def previous_role(manifest, windows):
                    for field, original in previous(2)["provenance"].items():
                        if field.startswith("parent_" + role + "_"):
                            windows["provenance"][field] = original
                self.assert_contract_failure(self.next_parent_request(
                    long_paths=long_paths, mutate=previous_role))
            self.assertEqual(self.run_request(valid).returncode, 0)

    def current_parent_request(self, *, long_paths, mutate=None):
        from tests.test_seed_manifest import default_parent_manifest, long_path_manifest
        profile = long_path_manifest if long_paths else default_parent_manifest

        def select(manifest, windows):
            manifest.clear()
            manifest.update(profile(1))
            windows.clear()
            windows.update(profile(2))
            if mutate is not None:
                mutate(manifest, windows)
        return self.promoted_request(select)

    def test_current_parent_profiles_accept_exact_count_plan_and_lineage(self):
        for long_paths in (False, True):
            valid = self.current_parent_request(long_paths=long_paths)
            result = self.run_request(valid)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
            for side in (0, 1):
                for count in (75, 78, True, 76.0, 77.0,
                              76 if long_paths else 77):
                    def change(manifest, windows):
                        (manifest, windows)[side]["provenance"]["source_input_count"] = count
                    self.assert_contract_failure(self.current_parent_request(
                        long_paths=long_paths, mutate=change))
            for field in ("native_build_plan_sha256", "linux_candidate_build_plan_sha256"):
                for digest in ("0" * 64,
                    "6aba99be40f915aa2adcb92ecb8341bef6f4a8a290e275fe47823ad380bd3748"
                    if long_paths else
                    "5647e926c96a50be0d5c7089a04ac3259e5e8c00ad9a32b50d0a78f11c16e3cc"):
                    def change(manifest, windows):
                        windows["provenance"][field] = digest
                    self.assert_contract_failure(self.current_parent_request(
                        long_paths=long_paths, mutate=change))
            self.assertEqual(self.run_request(valid).returncode, 0)

    def test_current_parent_profiles_reject_each_mixed_or_unknown_parent(self):
        from tests.test_seed_manifest import default_parent_manifest, long_path_manifest, selection_manifest
        for long_paths in (False, True):
            profile = long_path_manifest if long_paths else default_parent_manifest
            for side, fmt in enumerate((1, 2)):
                previous = selection_manifest(fmt)["provenance"]
                for field, original in profile(fmt)["provenance"].items():
                    if not field.startswith("parent_"):
                        continue
                    for changed in ("0" * len(original), previous[field]):
                        def change(manifest, windows):
                            (manifest, windows)[side]["provenance"][field] = changed
                        self.assert_contract_failure(self.current_parent_request(
                            long_paths=long_paths, mutate=change))
            if long_paths:
                def previous_generation(manifest, windows):
                    for selected, fmt in ((manifest, 1), (windows, 2)):
                        for field, value in selection_manifest(fmt)["provenance"].items():
                            if field.startswith("parent_"):
                                selected["provenance"][field] = value
                self.assert_contract_failure(self.current_parent_request(
                    long_paths=True, mutate=previous_generation))
            valid = self.run_request(self.current_parent_request(long_paths=long_paths))
            self.assertEqual(valid.returncode, 0, valid.stderr)

    def artifact_request(self, mutate=None):
        from tests.test_seed_manifest import artifact_manifest
        def select(manifest, windows):
            manifest.clear()
            manifest.update(artifact_manifest(1))
            windows.clear()
            windows.update(artifact_manifest(2))
            if mutate is not None:
                mutate(manifest, windows)
        return self.promoted_request(select)

    def test_artifact_candidate_requires_exact_plan_and_source_counts(self):
        result = self.run_request(self.artifact_request())
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
        for side in (0, 1):
            for count in (59, 66, 73, 75, 77):
                def mutate(manifest, windows):
                    (manifest, windows)[side]["provenance"]["source_input_count"] = count
                self.assert_contract_failure(self.artifact_request(mutate))
        for key, digest in (
            ("linux_candidate_build_plan_sha256", "fc1c7634d4cb6a9106c523fe7c5c82f38e2b8e3eb3b3dbce9166e93daa4116fe"),
            ("native_build_plan_sha256", "a31575236059b77a47bb58c79072754258c4762d30105319c451e407b7353f99"),
        ):
            def mutate(manifest, windows):
                windows["provenance"][key] = digest
            self.assert_contract_failure(self.artifact_request(mutate))

    def test_selection_candidate_requires_complete_artifact_parent_tuple(self):
        from tests.test_seed_manifest import artifact_manifest, selection_manifest

        def request(change=None):
            def select(manifest, windows):
                manifest.clear()
                manifest.update(selection_manifest(1))
                windows.clear()
                windows.update(selection_manifest(2))
                if change is not None:
                    change(manifest, windows)
            return self.promoted_request(select)

        baseline = self.run_request(request())
        self.assertEqual(baseline.returncode, 0, baseline.stderr)
        self.assertEqual(json.loads(baseline.stdout)["artifact_count"], 16)
        for side, fmt in enumerate((1, 2)):
            value = selection_manifest(fmt)
            previous = artifact_manifest(fmt)["provenance"]
            for key, expected in value["provenance"].items():
                if not key.startswith("parent_"):
                    continue
                for replacement in ("0" * len(expected), previous[key]):
                    self.assertNotEqual(expected, replacement)
                    def mutate(manifest, windows):
                        (manifest, windows)[side]["provenance"][key] = replacement
                    self.assert_contract_failure(request(mutate))
        for role in ("execution", "plan"):
            def mixed(manifest, windows):
                for suffix in ("source_revision", "manifest_sha256"):
                    key = "parent_" + role + "_seed_" + suffix
                    windows["provenance"][key] = artifact_manifest(2)["provenance"][key]
            result = self.run_request(request(mixed))
            self.assertEqual((result.returncode, result.stdout), (1, ""))
            self.assertIn("Windows seed parent generations differ", result.stderr)
        self.assertEqual(self.run_request(request()).returncode, 0)

    def test_artifact_candidate_rejects_unknown_and_mixed_utf8_parent_fields(self):
        from tests.test_seed_manifest import artifact_manifest
        for side, fmt in enumerate((1, 2)):
            value = artifact_manifest(fmt)
            for key, expected in value["provenance"].items():
                if not key.startswith("parent_"):
                    continue
                previous = (
                    "e4f2ed652e756b1abb375ec061923f5259799e01" if key.endswith("source_revision") else
                    "c715ce354c28b97c6b9c4e5702c98d368d07dff9e52bc2f0deb71ab3194d2395" if "execution" in key else
                    "da26556401dd20d039ed1175f3bf857c4c8bebd50fb52b3bd75a06b95fdf41ed")
                for replacement in ("0" * len(expected), previous):
                    self.assertNotEqual(replacement, expected)
                    def mutate(manifest, windows):
                        (manifest, windows)[side]["provenance"][key] = replacement
                    self.assert_contract_failure(self.artifact_request(mutate))
                    restored = self.run_request(self.artifact_request())
                    self.assertEqual(restored.returncode, 0, restored.stderr)

    def test_artifact_candidate_rejects_mixed_complete_windows_parent_generations(self):
        for role, digest in (
            ("execution", "c715ce354c28b97c6b9c4e5702c98d368d07dff9e52bc2f0deb71ab3194d2395"),
            ("plan", "da26556401dd20d039ed1175f3bf857c4c8bebd50fb52b3bd75a06b95fdf41ed"),
        ):
            def mutate(manifest, windows):
                for suffix in ("manifest_sha256", "source_revision"):
                    key = "parent_" + role + "_seed_" + suffix
                    replacement = digest if suffix == "manifest_sha256" else "e4f2ed652e756b1abb375ec061923f5259799e01"
                    self.assertNotEqual(windows["provenance"][key], replacement)
                    windows["provenance"][key] = replacement
            result = self.run_request(self.artifact_request(mutate))
            self.assertEqual((result.returncode, result.stdout), (1, ""))
            self.assertIn("Windows seed parent generations differ", result.stderr)

    def test_conditional_parent_rejects_each_unknown_or_mixed_identity(self):
        previous_revision = "142a9737f618ab8500308576a1c222501d639e5f"
        previous_linux = "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"
        previous_windows = "2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd"
        fields = (
            (0, "parent_seed_source_revision", previous_revision),
            (0, "parent_seed_manifest_sha256", previous_linux),
            (1, "parent_execution_seed_source_revision", previous_revision),
            (1, "parent_execution_seed_manifest_sha256", previous_windows),
            (1, "parent_plan_seed_source_revision", previous_revision),
            (1, "parent_plan_seed_manifest_sha256", previous_linux),
        )
        for side, key, previous in fields:
            for replacement in (previous, "0" * len(previous)):
                with self.subTest(side=side, key=key, replacement=replacement):
                    def mutate(manifest, windows):
                        provenance = (manifest, windows)[side]["provenance"]
                        self.assertNotEqual(provenance[key], replacement)
                        provenance[key] = replacement
                    self.assert_contract_failure(self.promoted_request(mutate))
                    restored = self.run_request(self.promoted_request())
                    self.assertEqual(restored.returncode, 0, restored.stderr)

    def test_profile_windows_parents_reject_mixed_complete_generations(self):
        for long_paths in (False, True):
            valid = self.current_parent_request(long_paths=long_paths)
            self.assertEqual(self.run_request(valid).returncode, 0)
            for role, digest in (
                ("execution", "2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd"),
                ("plan", "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"),
            ):
                with self.subTest(long_paths=long_paths, role=role):
                    def mutate(manifest, windows):
                        provenance = windows["provenance"]
                        key = f"parent_{role}_seed_manifest_sha256"
                        self.assertNotEqual(provenance[key], digest)
                        provenance[key] = digest
                        provenance[f"parent_{role}_seed_source_revision"] = (
                            "142a9737f618ab8500308576a1c222501d639e5f")
                    result = self.run_request(self.current_parent_request(
                        long_paths=long_paths, mutate=mutate))
                    self.assertEqual(result.returncode, 1, result.stdout)
                    self.assertEqual(result.stdout, "")
                    diagnostic = (
                        f"Windows seed {role} parent provenance differs" if long_paths
                        else "Windows seed parent generations differ")
                    self.assertIn(diagnostic, result.stderr)
                    self.assertEqual(self.run_request(valid).returncode, 0)

    def test_promoted_seed_rejects_mixed_plan_generations(self):
        for key, value in (
            ("linux_candidate_build_plan_sha256",
             "52dd857bcb74e079e7e2eec45eaa90a0a0838ad2f4e817bebc35c9904efbecbd"),
            ("native_build_plan_sha256",
             "98e09aab876a9fa37ec07c38a0a57a014549a14c0ab10c740b3f80ede9d65669"),
        ):
            with self.subTest(key=key):
                def mutate(manifest, windows):
                    windows["provenance"][key] = value
                self.assert_contract_failure(self.promoted_request(mutate))

    def test_promoted_seed_rejects_unknown_source_counts(self):
        for count in (60, 62, 65, 67, 68, 72, 74):
            with self.subTest(count=count):
                def mutate(manifest, windows):
                    manifest["provenance"]["source_input_count"] = count
                    windows["provenance"]["source_input_count"] = count
                self.assert_contract_failure(self.promoted_request(mutate))

    def test_utf8_seed_pair_requires_its_exact_plan_and_source_counts(self):
        wide_digest = "a31575236059b77a47bb58c79072754258c4762d30105319c451e407b7353f99"
        def select_wide(manifest, windows):
            from tests.test_seed_manifest import candidate_manifest
            manifest.clear()
            manifest.update(candidate_manifest(1))
            windows.clear()
            windows.update(candidate_manifest(2))
            for selected in (manifest, windows):
                for key in selected["provenance"]:
                    if key.startswith("parent_"):
                        selected["provenance"][key] = (
                            "e4f2ed652e756b1abb375ec061923f5259799e01" if key.endswith("source_revision") else
                            "c715ce354c28b97c6b9c4e5702c98d368d07dff9e52bc2f0deb71ab3194d2395" if "execution" in key else
                            "da26556401dd20d039ed1175f3bf857c4c8bebd50fb52b3bd75a06b95fdf41ed")
            manifest["provenance"]["source_input_count"] = 73
            windows["provenance"]["source_input_count"] = 73
            windows["provenance"]["native_build_plan_sha256"] = wide_digest
        result = self.run_request(self.promoted_request(select_wide))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["artifact_count"], 16)
        for linux_count, windows_count, digest in (
                (66, 73, wide_digest), (73, 66, wide_digest), (66, 66, wide_digest),
                (73, 73, "70158fd9780990ec0cd0ed1c4da1af9f22f8acbcb483324693fd46c2362177b9")):
            with self.subTest(counts=(linux_count, windows_count), digest=digest):
                def mutate(manifest, windows):
                    select_wide(manifest, windows)
                    manifest["provenance"]["source_input_count"] = linux_count
                    windows["provenance"]["source_input_count"] = windows_count
                    windows["provenance"]["native_build_plan_sha256"] = digest
                self.assert_contract_failure(self.promoted_request(mutate))

    def test_promoted_61_input_seed_pair_is_accepted(self):
        manifest = _manifest()
        manifest["provenance"]["source_input_count"] = 61
        manifest["provenance"]["parent_seed_manifest_sha256"] = (
            "a11c8af08eb1170d040dc6b361c30df321c088fcb4ae5becd6c2864995380622"
        )
        manifest["provenance"]["parent_seed_source_revision"] = (
            "83d00ce70e5607dc5c011bb97c6478121f24a21c"
        )
        manifest_bytes = _json_bytes(manifest)
        manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
        windows_manifest = _windows_manifest(manifest_digest)
        windows_manifest["provenance"]["source_input_count"] = 61
        windows_manifest["provenance"][
            "parent_execution_seed_manifest_sha256"
        ] = (
            "f5124cbddbeb55a61ce2f8ae93923daae512d6fec6732a532b1e8f0d15bed590"
        )
        windows_manifest["provenance"][
            "parent_execution_seed_source_revision"
        ] = "83d00ce70e5607dc5c011bb97c6478121f24a21c"
        windows_manifest["provenance"][
            "parent_plan_seed_manifest_sha256"
        ] = (
            "a11c8af08eb1170d040dc6b361c30df321c088fcb4ae5becd6c2864995380622"
        )
        windows_manifest["provenance"][
            "parent_plan_seed_source_revision"
        ] = "83d00ce70e5607dc5c011bb97c6478121f24a21c"

        result = self.run_request(
            _request(
                manifest=manifest,
                manifest_bytes=manifest_bytes,
                linux_manifest_digest=manifest_digest,
                windows_manifest=windows_manifest,
            )
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, SUCCESS_REPORT)
        self.assertEqual(result.stderr, "")

    def test_active_seed_parent_pair_is_accepted_for_the_next_promotion(self):
        revision = "142a9737f618ab8500308576a1c222501d639e5f"
        manifest = _manifest()
        manifest["provenance"].update(
            {
                "parent_seed_manifest_sha256": (
                    "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"
                ),
                "parent_seed_source_revision": revision,
            }
        )
        manifest_bytes = _json_bytes(manifest)
        manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
        windows_manifest = _windows_manifest(manifest_digest)
        windows_manifest["provenance"].update(
            {
                "parent_execution_seed_manifest_sha256": (
                    "2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd"
                ),
                "parent_execution_seed_source_revision": revision,
                "parent_plan_seed_manifest_sha256": (
                    "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"
                ),
                "parent_plan_seed_source_revision": revision,
            }
        )

        result = self.run_request(
            _request(
                manifest=manifest,
                manifest_bytes=manifest_bytes,
                linux_manifest_digest=manifest_digest,
                windows_manifest=windows_manifest,
            )
        )

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, SUCCESS_REPORT)
        self.assertEqual(result.stderr, "")

    def test_promoted_linux_parent_digest_and_revision_cannot_be_mixed(self):
        manifest = _manifest()
        manifest["provenance"]["parent_seed_manifest_sha256"] = (
            "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"
        )
        self.assert_contract_failure(_request(manifest=manifest))

    def test_promoted_windows_parent_digest_and_revision_cannot_be_mixed(self):
        promoted_parents = (
            (
                "parent_execution_seed_manifest_sha256",
                "2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd",
            ),
            (
                "parent_plan_seed_manifest_sha256",
                "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52",
            ),
        )
        for field, digest in promoted_parents:
            with self.subTest(field=field):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"][field] = digest
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )

    def test_windows_execution_and_plan_parents_must_share_a_generation(self):
        active_revision = "142a9737f618ab8500308576a1c222501d639e5f"
        active_parents = (
            {
                "parent_execution_seed_manifest_sha256": (
                    "2d2cb287d90dd942b95629472e72f74013d8fcc4da64187fe87c0bcd0973cccd"
                ),
                "parent_execution_seed_source_revision": active_revision,
            },
            {
                "parent_plan_seed_manifest_sha256": (
                    "7eeb40dcb6a66fbd6f3e5cc1798695d5b2895c8e1f693451684a9864f1733b52"
                ),
                "parent_plan_seed_source_revision": active_revision,
            },
        )
        for update in active_parents:
            with self.subTest(field=next(iter(update))):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"].update(update)
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )

    def test_retired_v1_linux_parent_pair_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest["provenance"].update(
            {
                "parent_seed_manifest_sha256": (
                    "b6e34a2e18dd18aba91c6358116eafde39953566efeadb224575ac8c13ab2c1b"
                ),
                "parent_seed_source_revision": (
                    "a17c9465911da41d59b7ada71733d36c39faa5ea"
                ),
            }
        )

        self.assert_contract_failure(_request(manifest=manifest))

    def test_retired_v1_windows_parent_pairs_are_rejected_for_v2(self):
        retired_parents = (
            (
                "parent_execution_seed_manifest_sha256",
                "parent_execution_seed_source_revision",
                "751e1d7787a4be08e4e86814bbb7473979fe2eb8a3292baed0241967f772eaef",
            ),
            (
                "parent_plan_seed_manifest_sha256",
                "parent_plan_seed_source_revision",
                "b6e34a2e18dd18aba91c6358116eafde39953566efeadb224575ac8c13ab2c1b",
            ),
        )
        for digest_field, revision_field, digest in retired_parents:
            with self.subTest(field=digest_field):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"].update(
                    {
                        digest_field: digest,
                        revision_field: (
                            "a17c9465911da41d59b7ada71733d36c39faa5ea"
                        ),
                    }
                )
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )

    def test_retired_v2_linux_parent_pair_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest["provenance"].update(
            {
                "parent_seed_manifest_sha256": (
                    "470fcd1b8b1a1506f26d3dd33d51f55d6896571aacb7329b792d4612f9434781"
                ),
                "parent_seed_source_revision": (
                    "0232cb57aad5d6bdfd7bd77499762514b2f0ebfd"
                ),
            }
        )

        self.assert_contract_failure(_request(manifest=manifest))

    def test_retired_v2_windows_parent_pairs_are_rejected_for_v2(self):
        retired_parents = (
            (
                "parent_execution_seed_manifest_sha256",
                "parent_execution_seed_source_revision",
                "e7e65908eb03eec43e44e2946b395723b164f5701d980aae8ffaaf1006c3d7e4",
            ),
            (
                "parent_plan_seed_manifest_sha256",
                "parent_plan_seed_source_revision",
                "470fcd1b8b1a1506f26d3dd33d51f55d6896571aacb7329b792d4612f9434781",
            ),
        )
        for digest_field, revision_field, digest in retired_parents:
            with self.subTest(field=digest_field):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"].update(
                    {
                        digest_field: digest,
                        revision_field: (
                            "0232cb57aad5d6bdfd7bd77499762514b2f0ebfd"
                        ),
                    }
                )
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )

    def test_retired_v2_windows_parent_generation_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest_bytes = _json_bytes(manifest)
        manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
        windows_manifest = _windows_manifest(manifest_digest)
        windows_manifest["provenance"].update(
            {
                "parent_execution_seed_manifest_sha256": (
                    "e7e65908eb03eec43e44e2946b395723b164f5701d980aae8ffaaf1006c3d7e4"
                ),
                "parent_execution_seed_source_revision": (
                    "0232cb57aad5d6bdfd7bd77499762514b2f0ebfd"
                ),
                "parent_plan_seed_manifest_sha256": (
                    "470fcd1b8b1a1506f26d3dd33d51f55d6896571aacb7329b792d4612f9434781"
                ),
                "parent_plan_seed_source_revision": (
                    "0232cb57aad5d6bdfd7bd77499762514b2f0ebfd"
                ),
            }
        )
        self.assert_contract_failure(
            _request(
                manifest=manifest,
                manifest_bytes=manifest_bytes,
                linux_manifest_digest=manifest_digest,
                windows_manifest=windows_manifest,
            )
        )

    def test_retired_16a_linux_parent_pair_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest["provenance"].update(
            {
                "parent_seed_manifest_sha256": (
                    "d16626ec2dc1fde37114b080e8e855022a4d5ac768eddb3777862ce24ad3ac9d"
                ),
                "parent_seed_source_revision": (
                    "16a86f5b1693e017c36c6d902df9946c5d674b17"
                ),
            }
        )

        self.assert_contract_failure(_request(manifest=manifest))


    def test_retired_16a_windows_parent_pairs_are_rejected_for_v2(self):
        retired_parents = (
            (
                "parent_execution_seed_manifest_sha256",
                "parent_execution_seed_source_revision",
                "bd4d5435301972fba4ba55e0edfe7451a876fd56b3dbe73fc60a4deca61e43dc",
            ),
            (
                "parent_plan_seed_manifest_sha256",
                "parent_plan_seed_source_revision",
                "d16626ec2dc1fde37114b080e8e855022a4d5ac768eddb3777862ce24ad3ac9d",
            ),
        )
        for digest_field, revision_field, digest in retired_parents:
            with self.subTest(field=digest_field):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"].update(
                    {
                        digest_field: digest,
                        revision_field: (
                            "16a86f5b1693e017c36c6d902df9946c5d674b17"
                        ),
                    }
                )
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )


    def test_retired_16a_windows_parent_generation_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest_bytes = _json_bytes(manifest)
        manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
        windows_manifest = _windows_manifest(manifest_digest)
        windows_manifest["provenance"].update(
            {
                "parent_execution_seed_manifest_sha256": (
                    "bd4d5435301972fba4ba55e0edfe7451a876fd56b3dbe73fc60a4deca61e43dc"
                ),
                "parent_execution_seed_source_revision": (
                    "16a86f5b1693e017c36c6d902df9946c5d674b17"
                ),
                "parent_plan_seed_manifest_sha256": (
                    "d16626ec2dc1fde37114b080e8e855022a4d5ac768eddb3777862ce24ad3ac9d"
                ),
                "parent_plan_seed_source_revision": (
                    "16a86f5b1693e017c36c6d902df9946c5d674b17"
                ),
            }
        )
        self.assert_contract_failure(
            _request(
                manifest=manifest,
                manifest_bytes=manifest_bytes,
                linux_manifest_digest=manifest_digest,
                windows_manifest=windows_manifest,
            )
        )


    def test_retired_9d2529_linux_parent_pair_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest["provenance"].update(
            {
                "parent_seed_manifest_sha256": (
                    "30adaac167ee6cdde136ce5d957e6b4ca0b0a2bdc23ff376436634a6a0db027e"
                ),
                "parent_seed_source_revision": (
                    "9d2529a718672edcd970f24960535db6ddbde5e4"
                ),
            }
        )

        self.assert_contract_failure(_request(manifest=manifest))


    def test_retired_9d2529_windows_parent_pairs_are_rejected_for_v2(self):
        retired_parents = (
            (
                "parent_execution_seed_manifest_sha256",
                "parent_execution_seed_source_revision",
                "6960e4cb8bd26c3711db85aede44655f0f9b83a0a2fc3612053bb5d91674ff6a",
            ),
            (
                "parent_plan_seed_manifest_sha256",
                "parent_plan_seed_source_revision",
                "30adaac167ee6cdde136ce5d957e6b4ca0b0a2bdc23ff376436634a6a0db027e",
            ),
        )
        for digest_field, revision_field, digest in retired_parents:
            with self.subTest(field=digest_field):
                manifest = _manifest()
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"].update(
                    {
                        digest_field: digest,
                        revision_field: (
                            "9d2529a718672edcd970f24960535db6ddbde5e4"
                        ),
                    }
                )
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )


    def test_retired_9d2529_windows_parent_generation_is_rejected_for_v2(self):
        manifest = _manifest()
        manifest_bytes = _json_bytes(manifest)
        manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
        windows_manifest = _windows_manifest(manifest_digest)
        windows_manifest["provenance"].update(
            {
                "parent_execution_seed_manifest_sha256": (
                    "6960e4cb8bd26c3711db85aede44655f0f9b83a0a2fc3612053bb5d91674ff6a"
                ),
                "parent_execution_seed_source_revision": (
                    "9d2529a718672edcd970f24960535db6ddbde5e4"
                ),
                "parent_plan_seed_manifest_sha256": (
                    "30adaac167ee6cdde136ce5d957e6b4ca0b0a2bdc23ff376436634a6a0db027e"
                ),
                "parent_plan_seed_source_revision": (
                    "9d2529a718672edcd970f24960535db6ddbde5e4"
                ),
            }
        )
        self.assert_contract_failure(
            _request(
                manifest=manifest,
                manifest_bytes=manifest_bytes,
                linux_manifest_digest=manifest_digest,
                windows_manifest=windows_manifest,
            )
        )


    def test_seed_pair_requires_matching_source_input_counts(self):
        for linux_count, windows_count in ((59, 61), (61, 59)):
            with self.subTest(
                linux_count=linux_count, windows_count=windows_count
            ):
                manifest = _manifest()
                manifest["provenance"]["source_input_count"] = linux_count
                manifest_bytes = _json_bytes(manifest)
                manifest_digest = hashlib.sha256(manifest_bytes).hexdigest()
                windows_manifest = _windows_manifest(manifest_digest)
                windows_manifest["provenance"][
                    "source_input_count"
                ] = windows_count
                self.assert_contract_failure(
                    _request(
                        manifest=manifest,
                        manifest_bytes=manifest_bytes,
                        linux_manifest_digest=manifest_digest,
                        windows_manifest=windows_manifest,
                    )
                )

    def test_observed_size_must_match_policy(self):
        policy = _policy()
        observations = _observations(policy)
        path, kind, size = observations[0]
        observations[0] = (path, kind, size + 1)
        self.assert_contract_failure(
            _request(policy=policy, observations=observations)
        )

    def test_observation_count_diagnostic_names_full_cohort(self):
        policy = _policy()
        observations = _observations(policy)[:-1]
        result = self.run_request(
            _request(policy=policy, observations=observations)
        )
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertEqual(result.stdout, "")
        self.assertEqual(
            result.stderr,
            "Cupid artifact-size contract failed: request does not contain "
            "sixteen artifact observations\n",
        )

    def test_policy_and_manifest_schemas_are_checked(self):
        policy = _policy()
        policy["schema"] = "cupid.artifact-size-policy.v0"
        self.assert_contract_failure(_request(policy=policy))

        manifest = _manifest()
        manifest["schema"] = "cupid.bootstrap-seed.v0"
        self.assert_contract_failure(_request(manifest=manifest))

        windows_manifest = _windows_manifest("3" * 64)
        windows_manifest["schema"] = "cupid.execution-seed.v0"
        self.assert_contract_failure(
            _request(
                linux_manifest_digest="3" * 64,
                windows_manifest=windows_manifest,
            )
        )

    def test_linux_seed_v2_provenance_is_checked(self):
        cases = (
            ("artifact_generation", "wrong"),
            ("parent_seed_manifest_sha256", "0" * 64),
            ("parent_seed_source_revision", "0" * 40),
            ("source_input_count", 57),
            ("source_input_count", 58),
            ("source_input_count", 62),
            ("source_input_count", 60),
        )
        for field, value in cases:
            with self.subTest(field=field):
                manifest = _manifest()
                manifest["provenance"][field] = value
                self.assert_contract_failure(_request(manifest=manifest))

        manifest = _manifest()
        manifest["provenance"]["producer_lineage"]["c"] = "wrong"
        self.assert_contract_failure(_request(manifest=manifest))

    def test_windows_seed_target_parent_and_source_revision_are_checked(self):
        digest = "3" * 64
        windows_manifest = _windows_manifest(digest)
        windows_manifest["target"]["abi"] = "wrong"
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

    def test_windows_seed_v2_plan_and_parent_provenance_are_checked(self):
        digest = "3" * 64
        cases = (
            ("linux_candidate_build_plan_sha256", "0" * 64),
            ("native_build_plan_sha256", "0" * 64),
            ("parent_execution_seed_manifest_sha256", "0" * 64),
            ("parent_execution_seed_source_revision", "0" * 40),
            ("parent_plan_seed_manifest_sha256", "0" * 64),
            ("parent_plan_seed_source_revision", "0" * 40),
            ("source_input_count", 57),
            ("source_input_count", 58),
            ("source_input_count", 62),
            ("source_input_count", 60),
        )
        for field, value in cases:
            with self.subTest(field=field):
                windows_manifest = _windows_manifest(digest)
                windows_manifest["provenance"][field] = value
                self.assert_contract_failure(
                    _request(
                        linux_manifest_digest=digest,
                        windows_manifest=windows_manifest,
                    )
                )

        windows_manifest = _windows_manifest("4" * 64)
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

        windows_manifest = _windows_manifest(digest)
        windows_manifest["provenance"]["source_revision"] = "5" * 40
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

    def test_windows_seed_accepts_the_native_plan_transition_window(self):
        digest = "3" * 64
        current_plan = (
            "98e09aab876a9fa37ec07c38a0a57a014549a14c0ab10c740b3f80ede9d65669"
        )
        windows_manifest = _windows_manifest(digest)
        windows_manifest["provenance"][
            "native_build_plan_sha256"
        ] = current_plan

        result = self.run_request(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout, SUCCESS_REPORT)
        self.assertEqual(result.stderr, "")
        obsolete_plan = (
            "c27481d2c532486648a1170a8a44b3b0020cea1460408f5606f340fb86976ed3"
        )
        for invalid in (
            current_plan.upper(),
            current_plan[:-1],
            obsolete_plan,
        ):
            with self.subTest(invalid=invalid):
                invalid_manifest = _windows_manifest(digest)
                invalid_manifest["provenance"][
                    "native_build_plan_sha256"
                ] = invalid
                self.assert_contract_failure(
                    _request(
                        linux_manifest_digest=digest,
                        windows_manifest=invalid_manifest,
                    )
                )

    def test_windows_seed_lineage_matches_the_checked_manifest_contract(self):
        checked_manifest = json.loads(
            (REPO_ROOT / WINDOWS_MANIFEST_PATH).read_text(encoding="utf-8")
        )
        digest = "3" * 64
        windows_manifest = _windows_manifest(digest)
        self.assertEqual(
            windows_manifest["provenance"]["producer_lineage"],
            checked_manifest["provenance"]["producer_lineage"],
        )
        result = self.run_request(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_windows_seed_requires_exact_six_name_inventory_and_producers(self):
        digest = "3" * 64
        windows_manifest = _windows_manifest(digest)
        windows_manifest["artifacts"].pop()
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

        windows_manifest = _windows_manifest(digest)
        windows_manifest["artifacts"][-1] = dict(
            windows_manifest["artifacts"][0]
        )
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

        windows_manifest = _windows_manifest(digest)
        windows_manifest["artifacts"][-1]["name"] = "other"
        windows_manifest["artifacts"][-1]["file"] = "other.exe"
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

        windows_manifest = _windows_manifest(digest)
        windows_manifest["artifacts"][0]["producer"] = False
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
            )
        )

    def test_windows_seed_sizes_and_digests_match_observations_and_policy(self):
        digest = "3" * 64
        windows_manifest = _windows_manifest(digest)
        windows_observations = _windows_observations(windows_manifest)
        path, kind, size, artifact_digest = windows_observations[0]
        windows_observations[0] = (path, kind, size + 1, artifact_digest)
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=windows_observations,
            )
        )

        windows_observations = _windows_observations(windows_manifest)
        path, kind, size, _artifact_digest = windows_observations[0]
        windows_observations[0] = (path, kind, size, "6" * 64)
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=windows_observations,
            )
        )

        windows_manifest["artifacts"][0]["size"] += 1
        windows_observations = _windows_observations(windows_manifest)
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=windows_observations,
            )
        )

    def test_windows_seed_observations_reject_duplicate_missing_and_unsafe(self):
        digest = "3" * 64
        windows_manifest = _windows_manifest(digest)
        windows_observations = _windows_observations(windows_manifest)
        duplicate = windows_observations[:-1] + [windows_observations[0]]
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=duplicate,
            )
        )
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=windows_observations[:-1],
            )
        )
        path, kind, size, artifact_digest = windows_observations[0]
        windows_observations[0] = (
            "bootstrap/seeds/i386-windows/../cupidasm.exe",
            kind,
            size,
            artifact_digest,
        )
        self.assert_contract_failure(
            _request(
                linux_manifest_digest=digest,
                windows_manifest=windows_manifest,
                windows_observations=windows_observations,
            )
        )
        self.assert_contract_failure(
            _request(windows_manifest_path="../manifest.json")
        )

    def test_policy_requires_exact_object_keys(self):
        policy = _policy()
        policy["unexpected"] = True
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        del policy["schema"]
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        policy["artifacts"][0]["unexpected"] = True
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        del policy["artifacts"][0]["reason"]
        self.assert_contract_failure(_request(policy=policy))

    def test_fixed_and_seed_owners_are_checked(self):
        policy = _policy()
        policy["artifacts"][0]["producer"] = "CupidLD"
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        seed_entry = next(
            entry
            for entry in policy["artifacts"]
            if entry["path"].endswith("/cupidc.elf")
        )
        seed_entry["producer"] = "CupidASM"
        self.assert_contract_failure(_request(policy=policy))

    def test_policy_seed_sizes_must_match_selected_manifest(self):
        policy = _policy()
        seed_entry = next(
            entry
            for entry in policy["artifacts"]
            if entry["path"].endswith("/cupidobj.elf")
        )
        seed_entry["exact_bytes"] += 1
        observations = _observations(policy)
        self.assert_contract_failure(
            _request(policy=policy, observations=observations)
        )

    def test_seed_manifest_requires_six_named_elf_artifacts_and_producers(self):
        manifest = _manifest()
        manifest["artifacts"][0]["file"] = "wrong.elf"
        self.assert_contract_failure(_request(manifest=manifest))

        manifest = _manifest()
        manifest["artifacts"].pop()
        self.assert_contract_failure(_request(manifest=manifest))

        manifest = _manifest()
        manifest["artifacts"][-1]["name"] = "cupidasm"
        manifest["artifacts"][-1]["file"] = "cupidasm.elf"
        self.assert_contract_failure(_request(manifest=manifest))

        manifest = _manifest()
        manifest["artifacts"][-1]["name"] = "other"
        manifest["artifacts"][-1]["file"] = "other.elf"
        self.assert_contract_failure(_request(manifest=manifest))

        manifest = _manifest()
        build = next(
            artifact
            for artifact in manifest["artifacts"]
            if artifact["name"] == "cupidbuild"
        )
        build["producer"] = True
        self.assert_contract_failure(_request(manifest=manifest))

    def test_observation_cohort_rejects_duplicate_missing_and_unknown_paths(self):
        policy = _policy()
        observations = _observations(policy)

        duplicate = observations[:-1] + [observations[0]]
        self.assert_contract_failure(
            _request(policy=policy, observations=duplicate)
        )

        self.assert_contract_failure(
            _request(policy=policy, observations=observations[:-1])
        )

        unknown = list(observations)
        _path, kind, size = unknown[-1]
        unknown[-1] = ("unknown/output.bin", kind, size)
        self.assert_contract_failure(
            _request(policy=policy, observations=unknown)
        )

    def test_policy_rejects_duplicate_missing_unknown_and_unsorted_paths(self):
        policy = _policy()
        policy["artifacts"][-1]["path"] = policy["artifacts"][0]["path"]
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        policy["artifacts"].pop()
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        policy["artifacts"][-1]["path"] = "unknown/output.bin"
        self.assert_contract_failure(_request(policy=policy))

        policy = _policy()
        policy["artifacts"][0], policy["artifacts"][1] = (
            policy["artifacts"][1],
            policy["artifacts"][0],
        )
        self.assert_contract_failure(_request(policy=policy))

    def test_malformed_json_and_integer_values_are_rejected(self):
        self.assert_contract_failure(_request(policy_bytes=b'{"schema":'))
        self.assert_contract_failure(_request(manifest_bytes=b"[] trailing"))
        self.assert_contract_failure(
            _request(windows_manifest_bytes=b'{"schema":')
        )
        windows_manifest = _windows_manifest("3" * 64)
        self.assert_contract_failure(
            _request(
                linux_manifest_digest="3" * 64,
                windows_manifest=windows_manifest,
                windows_manifest_bytes=(
                    _json_bytes(windows_manifest) + b" trailing"
                ),
            )
        )

        for value in (0, -1, 1.5, True, 1 << 80):
            with self.subTest(value=value):
                policy = _policy()
                policy["artifacts"][0]["exact_bytes"] = value
                self.assert_contract_failure(
                    _request(
                        policy=policy,
                        observations=_observations(_policy()),
                    )
                )

        manifest = _manifest()
        manifest["artifacts"][0]["size"] = 1.5
        self.assert_contract_failure(_request(manifest=manifest))

    def test_paths_must_be_canonical_and_safe(self):
        for unsafe in (
            "/boot/boot.bin",
            "kernel/../kernel.bin",
            "kernel//kernel.bin",
            "kernel\\kernel.bin",
            "./boot/boot.bin",
        ):
            with self.subTest(path=unsafe):
                policy = _policy()
                policy["artifacts"][0]["path"] = unsafe
                self.assert_contract_failure(_request(policy=policy))

        self.assert_contract_failure(_request(manifest_path="../manifest.json"))

    def test_policy_requires_nonempty_producer_and_reason(self):
        for field, value in (
            ("producer", ""),
            ("reason", ""),
            ("reason", " leading"),
            ("reason", "trailing "),
            ("reason", "two\nlines"),
        ):
            with self.subTest(field=field, value=value):
                policy = _policy()
                policy["artifacts"][0][field] = value
                self.assert_contract_failure(_request(policy=policy))

    def test_every_observation_must_be_regular(self):
        policy = _policy()
        for kind in (2, 3, 4, 0, 5):
            with self.subTest(kind=kind):
                observations = _observations(policy)
                path, _regular, size = observations[0]
                observations[0] = (path, kind, size)
                self.assert_contract_failure(
                    _request(policy=policy, observations=observations)
                )

    def test_truncated_and_trailing_snapshots_are_rejected(self):
        request = _request()
        for cut in (0, 1, 7, 8, 12, len(request) - 1):
            with self.subTest(cut=cut):
                self.assert_contract_failure(request[:cut])
        self.assert_contract_failure(_request(trailing=b"unexpected"))

    def test_usage_is_a_controlled_failure(self):
        for arguments in ((), ("check",), ("other", str(self.request_path))):
            with self.subTest(arguments=arguments):
                result = subprocess.run(
                    [self.contract, *arguments],
                    cwd=REPO_ROOT,
                    text=True,
                    capture_output=True,
                    timeout=10,
                )
                self.assertEqual(result.returncode, 2)
                self.assertEqual(result.stdout, "")
                self.assertTrue(
                    result.stderr.startswith(
                        "Cupid artifact-size contract failed:"
                    ),
                    result.stderr,
                )


if __name__ == "__main__":
    unittest.main()
