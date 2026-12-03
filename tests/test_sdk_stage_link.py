"""Compare the private CupidBuild SDK linker with a complete Python-built stage."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tools.bootstrap_toolchain import _validate_static_i386_elf
from tools.cupidc_toolchain_contracts import CONTRACT_PLANS, TARGET_ENTRY


WORKER = os.environ.get("CUPID_SDK_LINK_WORKER")
BOOTSTRAP_STAGE = os.environ.get("CUPID_SDK_LINK_BOOTSTRAP_STAGE")
REFERENCE_STAGE = os.environ.get("CUPID_SDK_LINK_REFERENCE_STAGE")
LINKER = "cupidld.exe" if os.name == "nt" else "cupidld.elf"
DEPENDENCY_OBJECTS = (
    {name + ".o" for plan in CONTRACT_PLANS for name in plan.link_objects}
    - {"as_elf.o", "contract.o"}
)
CONTRACT_IMAGES = tuple((plan.name, plan.artifact) for plan in CONTRACT_PLANS) + (
    ("runtime", "cupidc-runtime-contract.elf"),
)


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
