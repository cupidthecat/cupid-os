"""Exercise the reviewed seed profiles used to qualify the SDK verifier."""

import copy
import ctypes
import json
import unittest

from tests import test_seed_manifest as historical
from tests.test_seed_pair import bind
from tests.test_seed_release import ROOT, encode, release
from tools import bootstrap_toolchain as bootstrap
from tools.bootstrap_stage_release import BehaviorRelease


class SdkSeedReleaseTests(unittest.TestCase):
    records = []
    release_records = []
    unload = classmethod(historical.ManifestTests.unload.__func__)
    check = historical.ManifestTests.check
    check_release = historical.ManifestTests.check_release

    @classmethod
    def setUpClass(cls):
        historical.ManifestTests.setUpClass.__func__(
            cls, definitions=("-DCUPIDBUILD_SDK_SEED_PROFILE=1",))
        cls.pair_api = cls.library.test_pair
        cls.pair_api.argtypes = [ctypes.c_void_p, ctypes.c_size_t] * 4
        cls.pair_api.restype = ctypes.c_int

    def pair(self, long_paths, aliases):
        manifests = tuple(
            bootstrap.verify_seed_inputs(ROOT / "bootstrap/seeds" / host / "manifest.json")
            for host in ("i386-linux", "i386-windows")
        )
        linux_plan = bootstrap._candidate_build_plan(manifests[0].manifest["build_plan"],
                                                     include_sdk_verifier=True)
        windows_plan = bootstrap._windows_build_plan(
            linux_plan, utf8=True, long_paths=long_paths, user_link_aliases=aliases, observer_workers=True)
        snapshot = bootstrap.capture_source_snapshot(
            ROOT, linux_plan, windows_utf8=True, windows_long_paths=long_paths,
            windows_user_link_aliases=aliases, windows_observer_workers=True)
        record = release()
        record.update(
            source_revision="a" * 40,
            source_snapshot_sha256=bootstrap._source_snapshot_sha256(snapshot),
            source_input_count=len(snapshot),
            parent_source_revision=manifests[0].manifest["provenance"]["source_revision"],
            parent_linux_manifest_sha256=manifests[0].manifest_sha256,
            parent_windows_manifest_sha256=manifests[1].manifest_sha256,
            linux_plan_sha256=bootstrap._build_plan_sha256(linux_plan),
            windows_plan_sha256=bootstrap._build_plan_sha256(windows_plan),
        )
        documents = [
            json.loads(BehaviorRelease(encode(record), record, fmt, encode(linux_plan))
                       .manifest_bytes(parent.manifest_bytes, parent.artifact_bytes))
            for (fmt, parent) in zip(("elf32", "pe32"), manifests)
        ]
        return record, *documents

    def test_explicit_release_admits_only_the_matching_candidate_profile(self):
        for long_paths, aliases, count, profile in (
            (False, False, 140, 7), (True, False, 141, 8),
            (False, True, 141, 9), (True, True, 144, 11),
        ):
            with self.subTest(long_paths=long_paths, aliases=aliases):
                record, linux, windows = self.pair(long_paths, aliases)
                self.assertEqual(record["source_input_count"], count)
                self.check_release(record, linux, 1, expected=(6, 0))
                self.check_release(record, windows, 2, expected=(6, profile))
                self.check(linux, 1, accepted=False)
                self.check(windows, 2, accepted=False)
                payloads = (encode(record), *bind(linux, windows))
                diagnostic = ctypes.create_string_buffer(160)
                self.assertEqual(self.pair_api(
                    payloads[0], len(payloads[0]), payloads[1], len(payloads[1]),
                    payloads[2], len(payloads[2]), diagnostic, len(diagnostic)), 1, diagnostic.value)

    def test_linux_rejects_an_unknown_windows_profile_in_the_record(self):
        record, linux, _ = self.pair(True, False)
        self.check_release({**record, "windows_plan_sha256": "0" * 64}, linux, 1, accepted=False)

    def test_matching_record_cannot_replace_the_sdk_source_or_link_order(self):
        record, linux, _ = self.pair(True, True)
        for section in ("sources", "links"):
            with self.subTest(section=section):
                changed = copy.deepcopy(linux)
                if section == "sources":
                    changed["build_plan"]["sources"][-1]["path"] = "/toolchain/cupidbuild_main.cc"
                else:
                    changed["build_plan"]["links"]["cupidbuild"][-2:] = reversed(
                        changed["build_plan"]["links"]["cupidbuild"][-2:])
                self.check_release(record, changed, 1, accepted=False)
