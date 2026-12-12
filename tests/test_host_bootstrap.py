"""Exercise the seed-built driver. Python only checks the results."""
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

from tools import bootstrap_toolchain as bootstrap
from tools import cupidc_toolchain_contracts as sdk


ROOT = Path(__file__).resolve().parents[1]
SEEDS = ROOT / "bootstrap/seeds"
HOST = ROOT / "bootstrap/host"
WINDOWS = os.name == "nt"
TARGET, EXT = ("i386-windows", "exe") if WINDOWS else ("i386-linux", "elf")
LINUX = json.loads((SEEDS / "i386-linux/manifest.json").read_bytes())["build_plan"]
PROFILE = dict(windows_utf8=True, windows_long_paths=True,
               windows_user_link_aliases=True, windows_observer_workers=True)


def native_plan():
    if WINDOWS:
        return bootstrap._windows_build_plan(LINUX, utf8=True, long_paths=True,
                                             user_link_aliases=True, observer_workers=True)
    return LINUX


def products():
    plan = native_plan()
    objects = [row["name"] + ".o" for row in plan["sources"]]
    objects.extend(row["name"] + ".o" for row in plan.get("assembly_sources", [{"name": "start"}]))
    return set(objects) | {f"{name}.{EXT}" for name in plan["links"]}


class HostBootstrapTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.driver = ROOT / f"build/host-{TARGET}/cupidbuild-bootstrap.{EXT}"
        subprocess.run(["make", "-s", "-f", "bootstrap/host/Makefile", "verify",
                        "PYTHON=unavailable", "CC=unavailable"], cwd=ROOT, check=True)

    def invoke(self, command, checkout, *args, success=True):
        result = subprocess.run([self.driver, command, checkout, *args], cwd=ROOT,
                                env={**os.environ, "PATH": ""}, timeout=60,
                                capture_output=True, text=True)
        self.assertEqual(result.returncode == 0, success, result.stdout + result.stderr)
        return result

    def test_inventory_matches_both_reference_readers(self):
        rows = re.findall(r'^\s*\{"([^"]+)", ([A-Z |]+)\},$', (HOST / "inputs.inc").read_text(), re.M)
        self.assertEqual([path for path, _ in rows], sorted(set(path for path, _ in rows)))
        for flag, expected in (
            ("BOOT", bootstrap._source_input_paths(ROOT, LINUX, **PROFILE)),
            ("SDK", {p.relative_to(ROOT).as_posix()
                     for p in sdk._contract_input_paths(ROOT, include_sdk_link_worker=True)}),
            ("WORKER", sdk.SDK_STAGE_LINK_INPUTS),
        ):
            with self.subTest(flag=flag):
                self.assertEqual([name for name, flags in rows if flag in flags.split(" | ")],
                                 sorted(expected))

    def test_reject_changed_seed_on_either_host(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            seeds = root / "bootstrap/seeds"
            shutil.copytree(SEEDS, seeds)
            self.invoke("verify", root)
            for name in ("i386-linux/cupidc.elf", "i386-windows/cupidbuild.exe",
                         "i386-linux/manifest.json", "i386-windows/manifest.json", "release.json"):
                with self.subTest(name=name):
                    path = seeds / name
                    original = path.read_bytes()
                    path.write_bytes(bytes([original[0] ^ 1]) + original[1:])
                    self.invoke("verify", root, success=False)
                    path.write_bytes(original)
            (seeds / TARGET / f"foreign.{EXT}").write_bytes(b"unexpected")
            self.invoke("verify", root, success=False)

    def test_reject_new_headers_and_missing_sources_before_stage_two(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            (root / "toolchain/hosted/i386-linux/include").mkdir(parents=True)
            header = root / "toolchain/extra.h"
            header.write_text("/* unlisted */")
            result = self.invoke("bootstrap", root, "out", success=False)
            self.assertIn("Undeclared bootstrap input", result.stderr)
            self.assertFalse((root / "out").exists())
            header.unlink()
            result = self.invoke("bootstrap", root, "out", success=False)
            self.assertIn("Cannot capture link.ld", result.stderr)
            self.assertFalse((root / "out/stage-two").exists())

    @unittest.skipIf(WINDOWS, "WSL stages the Linux SDK")
    def test_stage_sdk_requires_a_numeric_workspace_id(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as temp:
            parent = Path(temp)
            for stage_id in ("", "../escape", "12x", "1" * 16):
                with self.subTest(stage_id=stage_id):
                    self.invoke("stage-sdk", ROOT, parent.name + "/cupidc-contracts",
                                stage_id, success=False)
                    self.assertEqual(list(parent.iterdir()), [])

    def test_do_not_overwrite_an_existing_build(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as temp:
            folder = Path(temp)
            saved = folder / "keep"
            saved.write_bytes(b"original")
            result = self.invoke("bootstrap", ROOT, folder.name, success=False)
            self.assertIn("new output directory", result.stderr)
            self.assertEqual(saved.read_bytes(), b"original")

    def test_byte_comparison_covers_tools_objects_and_directory_membership(self):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp).resolve()
            for stage in ("stage-three", "stage-four"):
                (folder / stage).mkdir()
                for name in products():
                    (folder / stage / name).write_bytes(name.encode())
            self.invoke("compare", ROOT, folder)
            for name in ("start.o", "cupidc_frontend.o", f"cupidbuild.{EXT}"):
                path = folder / "stage-four" / name
                data = path.read_bytes()
                path.write_bytes(data[:-1] + b"!")
                self.invoke("compare", ROOT, folder, success=False)
                path.write_bytes(data)
            (folder / "stage-three/extra.o").write_bytes(b"x")
            self.invoke("compare", ROOT, folder, success=False)

    @unittest.skipUnless(os.environ.get("CUPID_BOOTSTRAP_RESULT"), "requires a full bootstrap output")
    def test_complete_build_against_independent_requests_and_bytes(self):
        output = Path(os.environ["CUPID_BOOTSTRAP_RESULT"]).resolve()
        inputs = bootstrap._source_input_paths(ROOT, LINUX, **PROFILE)
        expected = {name: {"size": path.stat().st_size,
                           "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
                    for name, path in inputs.items()}
        record = (output / "source-inputs.json").read_bytes()
        self.assertEqual(hashlib.sha256(record).hexdigest(), bootstrap._source_snapshot_sha256(expected))
        producers = SEEDS / TARGET
        for stage in ("stage-two", "stage-three", "stage-four"):
            tools = {name: producers / f"{name}.{EXT}" for name in LINUX["links"]}
            if WINDOWS:
                _, request = bootstrap._windows_generation_request(tools, native_plan())
            else:
                groups = bootstrap._compiler_stage_sources(LINUX["sources"], LINUX["links"], ("start",))
                _, request = bootstrap._sdk_generation_request(tools, LINUX, *groups)
            self.assertEqual((output / f"{stage}.request").read_bytes(), request)
            producers = output / stage
            self.assertEqual({path.name for path in producers.iterdir()}, products())
        for name in sorted(products()):
            self.assertTrue((output / "stage-three" / name).read_bytes() ==
                            (output / "stage-four" / name).read_bytes(), name)

    @unittest.skipUnless(os.environ.get("CUPID_SDK_RESULT"), "requires an installed SDK")
    def test_published_sdk_matches_the_checkout(self):
        output = Path(os.environ["CUPID_SDK_RESULT"]).resolve()
        report = sdk.verify_publication(output)
        sdk.verify_publication_inputs(ROOT, report)
        self.assertEqual({row["path"] for row in report["artifacts"]},
                         set(sdk._expected_artifact_names()))

    @unittest.skipUnless(os.environ.get("CUPID_SDK_WORKSPACE"), "requires a staged SDK")
    def test_first_worker_bundle_and_full_source_request(self):
        workspace = Path(os.environ["CUPID_SDK_WORKSPACE"]).resolve()
        paths = bootstrap._source_input_paths(ROOT, LINUX, **PROFILE)
        paths.update({p.relative_to(ROOT).as_posix(): p
                      for p in sdk._contract_input_paths(ROOT, include_sdk_link_worker=True)})
        inputs = {name: {"size": p.stat().st_size, "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
                  for name, p in paths.items()}
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            sdk._write_sdk_source_bundle_request(temp, inputs)
            bundle, _ = sdk._write_contract_bundle(
                ROOT, temp / "worker.cupsrc", {name: inputs[name] for name in sdk.SDK_STAGE_LINK_INPUTS})
            self.assertTrue((temp / "sdk-contracts.request").read_bytes() ==
                            (workspace / "sdk-contracts.request").read_bytes())
            self.assertTrue(bundle.read_bytes() ==
                            (workspace / "source/sdk-stage-link/worker.cupsrc").read_bytes())

    @unittest.skipUnless(os.environ.get("CUPID_SDK_WORKSPACE"), "requires a staged SDK")
    def test_author_plan(self):
        from unittest.mock import patch
        workspace = Path(os.environ["CUPID_SDK_WORKSPACE"]).resolve()
        manifest = SEEDS / "i386-linux/manifest.json"
        context = sdk._encode_manifest_seed_context(
            json.loads(manifest.read_bytes()), hashlib.sha256(manifest.read_bytes()).hexdigest())
        boot = bootstrap._source_input_paths(ROOT, LINUX, **PROFILE)
        snapshot = {name: {"size": p.stat().st_size, "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
                    for name, p in boot.items()}
        inputs = sorted(p.relative_to(ROOT).as_posix()
                        for p in sdk._contract_input_paths(ROOT, include_sdk_link_worker=True))
        observations = (sorted(sdk._expected_artifact_names()), inputs, sorted(boot))
        with tempfile.TemporaryDirectory() as temp:
            temp = Path(temp)
            stages = []
            for name in ("stage-three", "stage-four"):
                directory = temp / "source" / f"contract-{name}"
                objects = {p.name: directory / f"{p.name}-contract.o" for p in sdk.CONTRACT_PLANS}
                objects.update(runtime=directory / "runtime-contract.o", as_elf=directory / "as_elf.o")
                binaries = {p.name: directory / p.artifact for p in sdk.CONTRACT_PLANS}
                binaries["runtime"] = directory / "cupidc-runtime-contract.elf"
                stages.append((objects, binaries, *sdk._bootstrap_stage_paths(
                    temp / "bootstrap" / name, include_sdk_verifier=True)))
            with patch.object(sdk, "_run_clean"):
                sdk._stage_sdk_author_request(
                    temp, temp / "worker", sdk.MANIFEST_CAPTURED_AUTHOR_MAGIC + context,
                    observations, bootstrap._source_snapshot_sha256(snapshot),
                    "bootstrap/seeds/i386-linux/manifest.json", tuple(zip(*stages)))
            self.assertEqual((temp / "sdk-author.plan").read_bytes(), (workspace / "sdk-author.plan").read_bytes())

    @unittest.skipUnless(os.environ.get("CUPID_TEST_SOURCE_DRIFT"), "requires one generation")
    def test_copy_changed_during_compilation(self):
        import time
        with tempfile.TemporaryDirectory(dir=ROOT) as temp:
            output = Path(temp) / "rebuild"
            with subprocess.Popen(
                [self.driver, "bootstrap", ROOT, output.relative_to(ROOT).as_posix()],
                cwd=ROOT, env={**os.environ, "PATH": ""}, stdout=subprocess.PIPE,
                stderr=subprocess.PIPE, text=True,
            ) as build:
                deadline = time.monotonic() + 120
                while not (output / "stage-two.request").is_file():
                    if build.poll() is not None or time.monotonic() > deadline:
                        self.fail("stage two did not start")
                    time.sleep(0.1)
                # Change only the private copy, leaving the checkout untouched.
                with (output / "link.ld").open("ab") as stream:
                    stream.write(b"\n")
                _, errors = build.communicate(timeout=12600)
            self.assertNotEqual(build.returncode, 0)
            self.assertIn("Copied sources changed", errors)
            self.assertFalse((output / "stage-three").exists())
