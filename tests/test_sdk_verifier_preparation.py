"""Check the hosted SDK verifier's fixed-point preparation plan."""

import contextlib
import copy
import io
import json
from pathlib import Path
import unittest

from tests.bootstrap_seed_fixture_profiles import historical_disk_manifest
from tests.checkout import guest_project_root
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
        self.parent_plan = historical_disk_manifest(manifest)["build_plan"]

    def test_sdk_source_and_definitions_are_captured_for_both_hosts(self):
        before = copy.deepcopy(self.parent_plan)
        default = bootstrap._candidate_build_plan(self.parent_plan)
        selected = bootstrap._candidate_build_plan(self.parent_plan, include_sdk_verifier=True)
        self.assertEqual(self.parent_plan, before)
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
        generation_profile = bootstrap._windows_plan_configuration(windows)
        self.assertTrue(generation_profile.generation_scheduler)
        for role, imports in windows["imports"].items():
            additions = {row["procedure"] for row in imports if row not in legacy_windows["imports"][role]}
            self.assertEqual(additions, {"GetTickCount64", "Sleep"} if role == "cupidbuild" else set())
            self.assertTrue(all(row in imports for row in legacy_windows["imports"][role]))
        self.assertEqual(windows["links"]["cupidbuild"].count(SDK_ROLE), 1)

        snapshot_options = dict(windows_utf8=True, windows_long_paths=True,
                                windows_user_link_aliases=True, windows_observer_workers=True)
        root = guest_project_root(ROOT)
        default_inputs = bootstrap._source_input_paths(root, default, **snapshot_options)
        selected_inputs = bootstrap._source_input_paths(root, selected, **snapshot_options)
        additions = (SDK_SOURCE, "toolchain/cupidbuild_sdk_generation_windows.inc",
                     "toolchain/hosted/i386-windows/generation_clock.asm")
        self.assertEqual(selected_inputs, {**default_inputs, **{name: root / name for name in additions}})

    def test_rebuilding_a_checked_sdk_plan_preserves_the_verifier(self):
        selected = bootstrap._candidate_build_plan(self.parent_plan, include_sdk_verifier=True)
        original = copy.deepcopy(selected)
        for explicit_selection in (False, True):
            with self.subTest(explicit_selection=explicit_selection):
                self.assertEqual(
                    bootstrap._candidate_build_plan(selected, include_sdk_verifier=explicit_selection),
                    original)
        self.assertEqual(selected, original)
        bootstrap._validate_build_plan({
            "build_plan": selected, "build_plan_sha256": bootstrap._build_plan_sha256(selected),
        }, promoted=True)

    def test_checked_sdk_plan_cannot_drop_or_reorder_the_verifier_link(self):
        selected = bootstrap._candidate_build_plan(self.parent_plan, include_sdk_verifier=True)
        for replacement in (["cupidbuild_sdk_manifest"], []):
            with self.subTest(replacement=replacement):
                changed = copy.deepcopy(selected)
                links = changed["links"]["cupidbuild"]
                links[:] = replacement + links[:-1]
                with self.assertRaisesRegex(bootstrap.BootstrapError, "checked SDK build plan differs"):
                    bootstrap._candidate_build_plan(changed)

    def test_sdk_source_role_and_path_cannot_be_overridden(self):
        for name, path in ((SDK_ROLE, "/toolchain/ctool.cc"), ("alternate", "/" + SDK_SOURCE)):
            with self.subTest(name=name, path=path):
                plan = copy.deepcopy(self.parent_plan)
                plan["sources"].append({"name": name, "path": path, "gnu_extensions": False})
                with self.assertRaisesRegex(bootstrap.BootstrapError, "reserved SDK verifier source"):
                    bootstrap._candidate_build_plan(plan, include_sdk_verifier=True)

    def test_windows_imports_require_the_exact_sdk_plan_and_input_count(self):
        selected = bootstrap._candidate_build_plan(self.parent_plan, include_sdk_verifier=True)
        for long_paths, aliases, count in (
            (False, False, 140), (True, False, 141), (False, True, 141), (True, True, 144),
        ):
            options = dict(utf8=True, long_paths=long_paths, user_link_aliases=aliases,
                           observer_workers=True)
            plan_digest = bootstrap._build_plan_sha256(bootstrap._windows_build_plan(selected, **options))
            for role in bootstrap.CANDIDATE_TOOL_NAMES:
                with self.subTest(role=role, aliases=aliases, long_paths=long_paths):
                    self.assertEqual(bootstrap._promoted_windows_imports(role, plan_digest, count),
                                     bootstrap._windows_profile_imports(
                                         role, **options, generation_scheduler=long_paths and aliases))
            with self.assertRaisesRegex(bootstrap.BootstrapError, "import profile differs"):
                bootstrap._promoted_windows_imports("cupidbuild", plan_digest, count - 1)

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
