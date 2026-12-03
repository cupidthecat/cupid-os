"""Check the hosted SDK verifier's fixed-point preparation plan."""

import contextlib
import copy
import io
import json
from pathlib import Path
import unittest

from tools import bootstrap_stage_release
from tools import bootstrap_toolchain as bootstrap


ROOT = Path(__file__).resolve().parents[1]
SDK_ROLE = "cupidbuild_sdk_manifest"
SDK_SOURCE = "toolchain/tests/toolchain_manifest_contract.cc"
LIVE = "CUPID_TOOLCHAIN_MANIFEST_LIVE=1"
CHECK_ONLY = "CUPID_TOOLCHAIN_MANIFEST_CHECK_ONLY=1"


class SdkVerifierPreparationTests(unittest.TestCase):
    def setUp(self):
        manifest = json.loads((ROOT / "bootstrap/seeds/i386-linux/manifest.json").read_bytes())
        self.installed = manifest["build_plan"]

    def test_sdk_source_and_definitions_are_captured_for_both_hosts(self):
        before = copy.deepcopy(self.installed)
        default = bootstrap._candidate_build_plan(self.installed)
        selected = bootstrap._candidate_build_plan(self.installed, include_sdk_verifier=True)
        self.assertEqual(self.installed, before)
        self.assertEqual(selected["sources"], [*default["sources"], {
            "name": SDK_ROLE, "path": "/" + SDK_SOURCE, "gnu_extensions": False,
        }])
        self.assertEqual(selected["links"], {
            **default["links"], "cupidbuild": [*default["links"]["cupidbuild"], SDK_ROLE],
        })
        self.assertEqual(bootstrap._sdk_verifier_definitions("cupidbuild_main", True), [LIVE])
        self.assertEqual(bootstrap._sdk_verifier_definitions(SDK_ROLE, True), [LIVE, CHECK_ONLY])
        self.assertEqual(bootstrap._sdk_verifier_definitions("seed_manifest", True),
                         ["CUPIDBUILD_SDK_SEED_PROFILE=1"])
        self.assertEqual(bootstrap._sdk_verifier_definitions("cupidbuild_main", False), [])

        options = dict(utf8=True, long_paths=True, user_link_aliases=True, observer_workers=True)
        windows = bootstrap._windows_build_plan(selected, **options)
        legacy_windows = bootstrap._windows_build_plan(default, **options)
        main = next(row for row in windows["sources"] if row["name"] == "cupidbuild_main")
        legacy_main = next(row for row in legacy_windows["sources"] if row["name"] == "cupidbuild_main")
        sdk = next(row for row in windows["sources"] if row["name"] == SDK_ROLE)
        self.assertEqual(main["definitions"], [*legacy_main["definitions"], LIVE])
        self.assertEqual(sdk["definitions"], [LIVE, CHECK_ONLY])
        self.assertEqual(windows["imports"], legacy_windows["imports"])
        self.assertEqual(windows["links"]["cupidbuild"].count(SDK_ROLE), 1)

        snapshot_options = dict(windows_utf8=True, windows_long_paths=True,
                                windows_user_link_aliases=True, windows_observer_workers=True)
        default_inputs = bootstrap._source_input_paths(ROOT, default, **snapshot_options)
        selected_inputs = bootstrap._source_input_paths(ROOT, selected, **snapshot_options)
        self.assertEqual(selected_inputs, {**default_inputs, SDK_SOURCE: ROOT / SDK_SOURCE})

    def test_sdk_source_role_and_path_cannot_be_overridden(self):
        for name, path in ((SDK_ROLE, "/toolchain/ctool.cc"), ("alternate", "/" + SDK_SOURCE)):
            with self.subTest(name=name, path=path):
                plan = copy.deepcopy(self.installed)
                plan["sources"].append({"name": name, "path": path, "gnu_extensions": False})
                with self.assertRaisesRegex(bootstrap.BootstrapError, "reserved SDK verifier source"):
                    bootstrap._candidate_build_plan(plan, include_sdk_verifier=True)

    def test_sdk_authoring_and_qualification_require_both_preparations(self):
        for command in ("author", "qualify-linux", "qualify-windows"):
            with self.subTest(command=command):
                errors = io.StringIO()
                with contextlib.redirect_stderr(errors), self.assertRaises(SystemExit) as result:
                    bootstrap_stage_release.main([
                        command, "--root", ".", "--linux-manifest", "linux.json",
                        "--windows-manifest", "windows.json", "--output", "output",
                        "--include-sdk-verifier",
                    ])
                self.assertEqual(result.exception.code, 2)
                self.assertIn("paired commands require both preparations", errors.getvalue())
