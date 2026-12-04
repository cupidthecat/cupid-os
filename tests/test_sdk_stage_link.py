"""Check private SDK compilation and compare links with a complete reference stage."""

import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from tools.bootstrap_toolchain import _validate_i386_relocatable, _validate_static_i386_elf
from tools.cupidc_toolchain_contracts import (
    CONTRACT_PLANS, CONTRACT_QUOTED_INCLUDE_ROOTS, GNU_CONTRACT_SOURCES,
    KERNEL_LANG_SOURCES, SDK_STAGE_LINK_SOURCE, TARGET_ENTRY,
    _snapshot_contract_inputs, _write_contract_bundle,
)


WORKER = os.environ.get("CUPID_SDK_LINK_WORKER")
BOOTSTRAP_STAGE = os.environ.get("CUPID_SDK_LINK_BOOTSTRAP_STAGE")
REFERENCE_STAGE = os.environ.get("CUPID_SDK_LINK_REFERENCE_STAGE")
LINKER = "cupidld.exe" if os.name == "nt" else "cupidld.elf"
COMPILER = "cupidc.exe" if os.name == "nt" else "cupidc.elf"
DEPENDENCY_OBJECTS = (
    {name + ".o" for plan in CONTRACT_PLANS for name in plan.link_objects}
    - {"as_elf.o", "contract.o"}
)
CONTRACT_IMAGES = tuple((plan.name, plan.artifact) for plan in CONTRACT_PLANS) + (
    ("runtime", "cupidc-runtime-contract.elf"),
)


class SdkStagePlanTests(unittest.TestCase):
    def test_native_compile_roles_match_the_legacy_source_options_and_budgets(self):
        root = Path(__file__).resolve().parents[1]
        text = (root / SDK_STAGE_LINK_SOURCE).read_text(encoding="utf-8")
        _, declaration, definition = text.partition("sdk_contract_compiles[] = {")
        table, end, _ = definition.partition("};")
        self.assertTrue(declaration and end, "SDK compile plans are missing")
        rows = re.findall(
            r'\{\s*"([^"]+)"\s*,\s*"([^"]+)"\s*,\s*(NULL|"[^"]+")\s*,\s*(\d+)u\s*,\s*([01])\s*\}',
            table,
        )
        plans = [(plan.name, plan.source, plan.compile_timeout) for plan in CONTRACT_PLANS]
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
            gnu = "1" if source in GNU_CONTRACT_SOURCES else "0"
            expected.append((role, "/" + source, include, str(seconds * 1000), gnu))
        self.assertCountEqual(rows, expected)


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
