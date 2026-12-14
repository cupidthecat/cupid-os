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
DRIVER_INPUTS = (
    "bootstrap/host/driver.cc", "toolchain/cupidbuild/observed_file.cc",
    "toolchain/cupidbuild/observed_file.h", "toolchain/cupidbuild/object_receipt.cc",
    "toolchain/cupidbuild/object_receipt.h",
)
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


class CheckoutEntryTests(unittest.TestCase):
    def test_default_parallel_build_full_build_and_run(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            view = root / "build/seed"
            (root / "bootstrap/host").mkdir(parents=True)
            (root / "boot").mkdir()
            (view / "boot").mkdir(parents=True)
            (view / "bootstrap/guest").mkdir(parents=True)
            (view / "bootstrap/guest/Makefile").write_text("guest-build:\n\t@echo worker\n")
            (root / "bootstrap/guest").mkdir()
            (root / "bootstrap/guest/boot_image.py").write_text(
                "from pathlib import Path\n"
                "Path('cupidos.img').write_bytes(b'editable')\n")
            (view / "boot/boot.bin").write_bytes(b"boot")
            (view / "cupidos.img").write_bytes(b"disk")
            shutil.copy2(HOST / "entry.mk", root / "bootstrap/host")
            (root / "Makefile").write_text("ENTRY_ROOT := .\nENTRY_DEFAULT := all\n"
                                           "include bootstrap/host/entry.mk\n")
            (root / "bootstrap/host/Makefile").write_text(
                "layout:\n\t@echo layout $(filter -j%,$(MAKEFLAGS))\n")
            (view / "Makefile").write_text(
                ".PHONY: all incremental run cupidos.img\n"
                "all incremental:\n\t@echo build-$@ $(filter -j%,$(MAKEFLAGS))\n"
                "cupidos.img:\n\t@echo unexpected-rebuild\n"
                "run run-headless: $(OS_IMAGE)\n\t@echo boot-verified-image $(OS_IMAGE)\n")

            def run(*args):
                env = {k: v for k, v in os.environ.items()
                       if k not in ("MAKEFLAGS", "MFLAGS", "MAKELEVEL", "CUPID_JOBS")}
                return subprocess.run(["make", "-s", *args], cwd=root, env=env,
                                      capture_output=True, text=True, check=True).stdout

            self.assertIn("build-incremental -j8", run())
            self.assertIn("build-incremental -j3", run("CUPID_JOBS=3"))
            self.assertIn("build-incremental -j1", run("-j1"))
            self.assertIn("build-all -j2", run("-j2", "all"))
            for target in ("all", "cupidos.img", "headless-image", "incremental"):
                self.assertIn("worker", run(target))
                self.assertEqual((root / "cupidos.img").read_bytes(), b"editable")
            self.assertIn("build-all", run("PRODUCTION_SEED_MANIFEST=custom"))
            self.assertEqual((root / "cupidos.img").read_bytes(), b"disk")
            boot = run("run")
            self.assertIn("build-incremental", boot)
            self.assertIn("boot-verified-image ../../cupidos.img", boot)
            self.assertIn("boot-verified-image ../../cupidos.img", run("run-headless"))
            self.assertNotIn("unexpected-rebuild", boot)
            self.assertEqual((root / "cupidos.img").read_bytes(), b"editable")
            self.assertEqual((root / "boot/boot.bin").read_bytes(), b"boot")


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

    @unittest.skipIf(WINDOWS, "WSL stages the Linux SDK")
    def test_sdk_worker_count_is_checked_before_creating_a_workspace(self):
        with tempfile.TemporaryDirectory(dir=ROOT) as temp:
            output = Path(temp).name + "/cupidc-contracts"
            for command, args in (("sdk", ()), ("stage-sdk", ("123",))):
                for jobs in ("", "0", "9", "01", "2x"):
                    with self.subTest(command=command, jobs=jobs):
                        result = self.invoke(command, ROOT, output, *args, jobs, success=False)
                        self.assertIn("SDK jobs must be between 1 and 8", result.stderr)
                        self.assertEqual(list(Path(temp).iterdir()), [])

    @unittest.skipIf(WINDOWS, "WSL stages the Linux SDK")
    def test_sdk_checks_module_headers_before_starting_stage_two(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            (root / "toolchain/hosted/i386-linux/include").mkdir(parents=True)
            for directory in ("cupiddis", "cupidc_object"):
                (root / "toolchain/tests" / directory).mkdir(parents=True)
            for directory in ("cupiddis", "cupidc_object"):
                logical = f"toolchain/tests/{directory}/extra.h"
                extra = root / logical
                extra.write_text("/* unlisted */")
                for jobs in ("1", "8"):
                    with self.subTest(directory=directory, jobs=jobs):
                        result = self.invoke("sdk", root, "out/cupidc-contracts", jobs, success=False)
                        self.assertIn(f"Undeclared bootstrap input: {logical}", result.stderr)
                        self.assertFalse((root / "out").exists())
                extra.unlink()

    def test_incremental_plan_tracks_sources_objects_and_configuration(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            order = root / "bootstrap/cupiddis-production-inputs.txt"
            profile = root / "build/bootstrap/doom-cupidc-inputs.json"
            receipt = profile.with_name("kernel-objects.bin")
            files = {
                "kernel/fs/file.o": "kernel/fs/file.cc", "drivers/demo.o": "drivers/demo.cc",
                "toolchain/x.o": "toolchain/x.cc", "src/apps/bin/ls.o": "src/apps/bin/ls.cc", "src/apps/bin/x.h.o": "src/apps/bin/x.h",
                "demos/test.o": "demos/test.asm", "god/test.o": "god/test.DD",
                "cupidos-txt/test.o": "cupidos-txt/test.CTXT", "image.bmp.o": "image.bmp",
            }
            for path in [*files, *files.values(), "Makefile", *DRIVER_INPUTS, profile]:
                target = root / path
                target.parent.mkdir(exist_ok=True, parents=True)
                target.write_bytes(b"original")
            order.write_text("\n".join([*files, "src/kernel/cpu/isr.o", "kernel/cpu/ksyms_data.o",
                                        "kernel/util/bin_programs_gen.o", "kernel/kernel.elf"]))

            def plan():
                key, *objects, ready = self.invoke("plan", root).stdout.split()
                self.assertEqual(ready, "ready")
                return key, set(objects)

            key, cold = plan()
            self.assertFalse(cold)
            self.invoke("record", root, key)
            saved = receipt.read_bytes()
            self.assertEqual(plan(), (key, set(files)))
            for path, missing in [("kernel/fs/file.cc", {"kernel/fs/file.o"}), ("src/apps/bin/ls.o", {"src/apps/bin/ls.o"}),
                                  ("drivers/demo.cc", {"drivers/demo.o"}), (profile, set(files)),
                                  ("Makefile", set(files)), *((p, set(files)) for p in DRIVER_INPUTS)]:
                with self.subTest(path=path):
                    target = root / path
                    old = target.stat()
                    target.write_bytes(b"modified")
                    os.utime(target, ns=(old.st_atime_ns, old.st_mtime_ns))
                    self.assertEqual(plan()[1], set(files) - missing)
                    if path != "src/apps/bin/ls.o":
                        self.invoke("record", root, key, success=False)
                        self.assertEqual(receipt.read_bytes(), saved)
                    target.write_bytes(b"original")
            (root / "src/apps/bin/ls.o").unlink()
            self.assertEqual(plan()[1], set(files) - {"src/apps/bin/ls.o"})
            self.invoke("record", root, key, success=False)
            self.assertEqual(receipt.read_bytes(), saved)
            receipt.write_bytes(saved[:-1] + bytes([saved[-1] ^ 1]))
            self.assertEqual(plan(), (key, set()))
            order.write_text("drivers/demo.o\n" * 513)
            self.invoke("plan", root, success=False)
            order.write_text("kernel/a%.o\n")
            self.invoke("plan", root, success=False)

    def test_incremental_make_skips_only_verified_objects_with_old_timestamps(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            target = root / self.driver.relative_to(ROOT)
            target.parent.mkdir(parents=True)
            shutil.copy2(self.driver, target)
            for name in (*DRIVER_INPUTS, "build/bootstrap/doom-cupidc-inputs.json",
                         "drivers/demo.cc", "drivers/demo.o"):
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"original")
            (root / "bootstrap/cupiddis-production-inputs.txt").write_text("drivers/demo.o\n")
            make = (ROOT / "Makefile").read_text()
            rules = make[make.index("$(KERNEL_OBJS) $(BOOTLOADER) $(KERNEL): FORCE"):
                         make.index("# Add new rule for paging.o")]
            (root / "Makefile").write_text(
                "KERNEL_OBJS := drivers/demo.o\n"
                "DOOM_CUPIDC_INPUT_MANIFEST := build/bootstrap/doom-cupidc-inputs.json\n"
                f"PRODUCTION_SEED_MANIFEST := bootstrap/seeds/{TARGET}/manifest.json\n"
                "PRODUCTION_SEED_RELEASE := bootstrap/seeds/release.json\n"
                ".PHONY: FORCE all\nall: drivers/demo.o\n"
                "drivers/demo.o: drivers/demo.cc Makefile\n\t@echo compile-demo\n" + rules)
            os.utime(root / "drivers/demo.o", (946684800, 946684800))

            def schedule():
                return subprocess.run(["make", "-sn", "_incremental"], cwd=root, check=True,
                                      capture_output=True, text=True).stdout

            self.assertIn("compile-demo", schedule())
            self.invoke("record", root, self.invoke("plan", root).stdout.split()[0])
            self.assertNotIn("compile-demo", schedule())
            (root / "drivers/demo.cc").write_bytes(b"modified")
            self.assertIn("compile-demo", schedule())

    def test_host_hashes_match_sha256_at_padding_and_stream_boundaries(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            profile = root / "build/bootstrap/doom-cupidc-inputs.json"
            for path in ("Makefile", *DRIVER_INPUTS, profile):
                target = root / path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(b"input")
            lengths = (0, 1, 55, 56, 63, 64, 65, 65535, 65536, 65537)
            objects = []
            digests = bytearray()
            for size in lengths:
                source = root / f"asset{size}.bmp"
                data = bytes(i % 251 for i in range(size))
                source.write_bytes(data)
                digests.extend(hashlib.sha256(data).digest())
                objects.append(source.name + ".o")
                (root / objects[-1]).write_bytes(b"wrapped")
            (root / "bootstrap/cupiddis-production-inputs.txt").write_text("\n".join(objects))
            key = self.invoke("plan", root).stdout.split()[0]
            self.invoke("record", root, key)
            receipt = profile.with_name("kernel-objects.bin").read_bytes()
            self.assertIn(bytes(digests), receipt)
            self.assertEqual(hashlib.sha256(receipt[:-32]).digest(), receipt[-32:])
            self.assertEqual(hashlib.sha256(receipt[:-32 * (len(objects) + 1)]).hexdigest(), key)

    def test_build_receipt_checks_header_dependencies_products_and_image_bytes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp).resolve()
            shutil.copytree(SEEDS, root / "bootstrap/seeds")
            objects = {"drivers/ata.o", "kernel/doom/src/demo.o", "image.bmp.o"}
            (root / "bootstrap/cupiddis-production-inputs.txt").write_text("\n".join(sorted(objects)))
            profile = "build/bootstrap/doom-cupidc-inputs.json"
            launcher = f"build/host-{TARGET}/cupidbuild.{EXT}"
            inputs = (
                "Makefile", *DRIVER_INPUTS, "bootstrap/host/Makefile", "bootstrap/host/blocks.asm",
                "toolchain/cupidbuild_compile_inputs.inc", launcher, profile, "drivers/ata.cc",
                "drivers/ata.h", "kernel/core/debug.h", "kernel/core/kernel.h", "kernel/core/ports.h",
                "kernel/core/types.h", "kernel/cpu/isr.h", "kernel/fs/blockdev.h",
                "kernel/doom/src/demo.cc", "image.bmp", "link.ld", "src/boot/boot.asm",
                "src/kernel/cpu/isr.asm", "src/kernel/scheduler/context_switch.asm",
                "src/kernel/smp/smp_trampoline.S", "src/kernel/doom/raster_i386.asm",
                "bootstrap/artifact-size-policy.json", "test_iso/big_pattern.asm",
                "test_iso/fixtures.manifest", "test_iso/fixtures/big.bin", "test_iso/fixtures/gen_big.sh",
                "test_iso/fixtures/jpeg_baseline_8x8.jpg", "test_iso/fixtures/long_named_file.txt",
                "test_iso/fixtures/readme.txt", "test_iso/fixtures/sub/nested.txt", "test_iso/hello.iso",
            )
            products = (
                "boot/boot.bin", "src/kernel/cpu/isr.o", "src/kernel/scheduler/context_switch.o",
                "src/kernel/doom/raster_i386.o", "kernel/smp_trampoline.bin",
                "src/kernel/smp/smp_trampoline.o", "kernel/kernel.elf.pass1", "kernel/kernel.elf",
                "kernel/cpu/ksyms_data.cc", "kernel/cpu/ksyms_data.o", "kernel/kernel.bin",
                *(f"kernel/util/{name}_programs_gen.{ext}"
                  for name in ("bin", "docs", "demos") for ext in ("cc", "o")),
            )
            for name in (*inputs, *products, *objects):
                target = root / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(b"original")

            def plan(mode="default"):
                result = self.invoke("build-receipt", root, "plan", mode)
                key, *reuse, end = result.stdout.split()
                self.assertEqual(end, "ready")
                return key, set(reuse)

            key, cold = plan()
            self.assertFalse(cold)
            self.invoke("build-receipt", root, key, "default", success=False)
            disk = root / "cupidos.img"
            with disk.open("wb") as stream:
                stream.truncate(200 * 1048576)
            self.invoke("build-receipt", root, key, "default")
            self.assertEqual(plan(), (key, objects | {"image"}))
            self.assertEqual(plan("custom"), (key, objects | {"kernel"}))
            self.invoke("build-receipt", root, "plan", "invalid", success=False)
            for name, expected in (
                ("drivers/ata.h", objects - {"drivers/ata.o"}),
                (profile, objects - {"kernel/doom/src/demo.o"}),
                ("image.bmp.o", objects - {"image.bmp.o"}),
                ("link.ld", objects), ("kernel/kernel.elf", objects),
                ("kernel/cpu/ksyms_data.cc", objects), ("test_iso/hello.iso", objects | {"kernel"}),
                (launcher, set()), ("cupidos.img", objects | {"kernel"}),
            ):
                with self.subTest(name=name):
                    target = root / name
                    old = target.stat()
                    with target.open("r+b") as stream:
                        stream.write(b"modified")
                    os.utime(target, ns=(old.st_atime_ns, old.st_mtime_ns))
                    self.assertEqual(plan()[1], expected)
                    if name in inputs:
                        self.invoke("build-receipt", root, key, "default", success=False)
                    if target != disk:
                        target.write_bytes(b"original")
            self.invoke("build-receipt", root, key, "custom")
            self.assertEqual(plan(), (key, objects | {"kernel"}))

    def test_bootstrap_rejects_out_of_range_worker_counts(self):
        for value in ("0", "9", "12", "2x"):
            with self.subTest(value=value):
                result = self.invoke("bootstrap", ROOT, "unused", value, success=False)
                self.assertIn("between 1 and 8", result.stderr)
                self.assertFalse((ROOT / "unused").exists())
        if WINDOWS:
            result = self.invoke("bootstrap", ROOT, "unused", "8", success=False)
            self.assertIn("requires two workers", result.stderr)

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
                # The local Linux driver selects concurrency independently
                # of the signed seed plan. Check the entire resulting request.
                offset = len(b"CUPGEN1\n") + 4 * hashlib.sha256().digest_size
                jobs = int(os.environ.get("CUPID_BOOTSTRAP_JOBS", 8))
                request = request[:offset] + jobs.to_bytes(4, "little") + request[offset + 4:]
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
                objects.update({name: directory / f"{name}-contract.o" for name in sdk.CONTRACT_MODULES})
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
