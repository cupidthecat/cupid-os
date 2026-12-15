## @file
#  @brief Check the source-only guest plan and its output inventory.

from io import StringIO
from pathlib import Path, PurePosixPath, PureWindowsPath
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import DEFAULT, patch

from tools.checkout_paths import guest_project_root, in_checkout, iso_fixture_root
from tests.private_cupidc.harness import PrivateCupidCHarness


GUEST_TOOLS = Path(__file__).resolve().parents[1] / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST_TOOLS), *sys.path]):
    import boot_image
    import check_guest_checkout as checkout
    import check_guest_cupid_corpus as cupid_corpus
    import check_guest_disk_runtime as disk_runtime
    import check_guest_kernel_plan as kernel_plan
    import check_guest_profile_runtime as profiles
    import check_guest_release_runtime as release_runtime
    import check_guest_source_plan as guest_plan
    import check_guest_toolchain_project as toolchain_project
    from tools.cupidc_kernel_compile import KernelCompileError


class GuestElfTests(PrivateCupidCHarness):
    def test_corpus_checks_segment_layout_entry_and_complete_file_length(self):
        self._assert_halfword_runtime(cupid_corpus.ELF_CHECK + r"""
            int main() {
                U32 h[32] = {
                    0x464c457f, 0x10101, 0, 0, 0x30002, 1, 0x1100002, 52, 0, 0, 0x200034, 1, 0,
                    1, 128, 0x1100000, 0x1100000, 3, 3, 5, 4,
                    1, 132, 0x1200000, 0x1200000, 7, 7, 6, 4
                };
                if (!valid_shell_elf(h, 132) || valid_shell_elf(h, 131)) return 1;
                h[11] = 2;
                if (!valid_shell_elf(h, 139) || valid_shell_elf(h, 138) ||
                    valid_shell_elf(h, 140)) return 2;
                h[6]++;
                if (valid_shell_elf(h, 139)) return 3;
                h[6]--;
                h[22] = 130;
                if (valid_shell_elf(h, 139)) return 4;
                h[22] = 132;
                h[27] = 7;
                if (valid_shell_elf(h, 139)) return 5;
                h[27] = 6;
                h[17] = 0xffffffffU;
                if (valid_shell_elf(h, 139)) return 6;
                return 0;
            }
        """)


class GuestMakeTests(unittest.TestCase):
    def test_engine_and_guest_tools_build_without_python(self):
        targets = ("all", "guest-compiler", "guest-assembler", "guest-disassembler",
                   "guest-raw", "guest-linker", "guest-build", "guest-media-build",
                   "guest-checkout", "guest-object", "guest-install", "guest-ksyms", "guest-disk")
        guest = guest_project_root(GUEST_TOOLS.parents[1]) / "bootstrap/guest"
        for host in ("Linux", "Windows_NT"):
            with self.subTest(host=host):
                extra = ("../../build/guest-engine/start.o",) if host == "Linux" else ()
                plan = subprocess.run(
                    ("make", "-Bn", f"OS={host}", "PYTHON=forbidden-python", *targets, *extra),
                    cwd=guest, text=True, capture_output=True, check=True,
                ).stdout
                self.assertNotIn("forbidden-python", plan)
                self.assertNotIn("bootstrap_toolchain.py", plan)
                self.assertIn("--tool cupidc", plan)
                self.assertIn("--tool cupidld", plan)
                if extra:
                    self.assertIn("assemble-cupidasm-object", plan)
                    self.assertIn("--source toolchain/hosted/i386-linux/start.asm", plan)

    @unittest.skipUnless(sys.platform.startswith("linux"), "Linux startup contract")
    def test_startup_assembly_keeps_the_previous_object_on_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            guest = root / "bootstrap/guest"
            guest.mkdir(parents=True)
            shutil.copyfile(GUEST_TOOLS / "Makefile", guest / "Makefile")
            shutil.copytree(GUEST_TOOLS.parent / "seeds", root / "bootstrap/seeds")
            startup = Path("toolchain/hosted/i386-linux/start.asm")
            source = root / startup
            source.parent.mkdir(parents=True)
            shutil.copyfile(GUEST_TOOLS.parents[1] / startup, source)
            output = root / "build/guest-engine/start.o"
            command = ("make", "-B", "PYTHON=false", "../../build/guest-engine/start.o")
            subprocess.run(command, cwd=guest, check=True, capture_output=True)
            original = output.read_bytes()
            self.assertTrue(original.startswith(b"\x7fELF"))
            source.write_bytes(b"bits 32\nunknown_start_instruction\n")
            rejected = subprocess.run(command, cwd=guest, capture_output=True)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn(b"cupidasm", rejected.stderr.lower())
            self.assertEqual(output.read_bytes(), original)


class GuestCheckoutInventoryTests(unittest.TestCase):
    def test_cli_checks_the_editable_layout_against_staged_recipes(self):
        root = GUEST_TOOLS.parents[1]
        result = subprocess.run(
            [sys.executable, "-B", guest_plan.__file__, "--check-project-layout"],
            cwd=root, capture_output=True, text=True, timeout=360,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("matches the production recipes", result.stdout)
        build = root / "build/seed" if in_checkout(root) else root
        self.assertEqual(guest_plan.BUILD, build / "build/guest-engine")

    def test_checked_inventory_matches_git_and_covers_hosted_tool_sources(self):
        root = GUEST_TOOLS.parents[1]
        paths = guest_plan.checkout_source_paths(root)
        for name in ("toolchain/cupidbuild/cupidbuild_main.cc", "toolchain/cupiddis/cupiddis_main.cc",
                     "toolchain/hosted/i386-linux/runtime.cc", "toolchain/hosted/i386-windows/runtime.cc",
                     "toolchain/cupidasm/guest/cupidasm_guest.cc", "toolchain/cupidbuild/guest/cupidbuild_kernel.cc",
                     "toolchain/cupidc/guest/cupidc_engine.h", "toolchain/cupiddis/guest/cupiddis_guest.cc",
                     "toolchain/cupidld/guest/cupidld_guest.cc", "toolchain/cupidobj/guest/cupidobj_guest.cc",
                     "toolchain/shared/guest/guest_job.h",
                     "src/kernel/lang/shell/shell_builtins.cc", "src/kernel/lang/shell/shell_dispatch.cc",
                     "src/kernel/lang/shell/shell_internal.h",
                     "src/kernel/lang/cupidc/cupidc.cc",
                     "src/kernel/lang/cupidc/bindings/cupidc_bindings.cc",
                     "src/kernel/lang/cupidc/bindings/cupidc_bindings.h",
                     "src/kernel/lang/cupidc/bindings/cupidc_desktop.cc",
                     "src/kernel/doom/src/d_main.cc", "tools/bootstrap_toolchain.py"):
            self.assertTrue(Path(name) in paths, f"missing {name}")
        self.assertFalse(any(path.suffix in {".elf", ".exe", ".o"} for path in paths))

    def test_guest_checkout_includes_every_tracked_production_source(self):
        root = GUEST_TOOLS.parents[1]
        audit = json.loads((root / "bootstrap/audits/active-build.json").read_bytes())
        active = {Path(row["path"]) for row in audit["sources"] if row["origin"] == "tracked"}
        self.assertTrue(active)
        names = guest_plan.checkout_names(root)
        self.assertEqual({names.get(p, p) for p in active} - guest_plan.checkout_source_paths(root), set())

    def test_manual_index_and_guest_sources_cover_the_shipped_pages(self):
        root = GUEST_TOOLS.parents[1]
        manuals = root / "cupidos-txt"
        index = manuals / "00INDEX.CTXT"
        pages = {path.name for path in manuals.glob("*.CTXT")}
        indexed = set(re.findall(r"open:([\w-]+[.]CTXT)\b", index.read_text(encoding="utf-8")))
        self.assertEqual(indexed | {index.name}, pages)
        inventory = guest_plan.checkout_source_paths(root)
        for name in sorted(pages):
            with self.subTest(page=name):
                self.assertIn(Path("cupidos-txt") / name, inventory)
                text = (manuals / name).read_text(encoding="utf-8")
                for link in re.findall(r"open:([\w-]+[.]CTXT)\b", text, re.IGNORECASE):
                    self.assertIn(link.upper(), pages)

    def test_work_disk_has_one_editable_copy_per_source(self):
        root = GUEST_TOOLS.parents[1]
        old, new = Path("kernel/fs/ramfs.cc"), Path("src/kernel/fs/ramfs/ramfs.cc")
        pairs = guest_plan.checkout_files(root, {old, new})
        self.assertEqual(pairs, [(new, new if (root / new).is_file() else old)])
        self.assertTrue((root / pairs[0][1]).is_file())

    def test_checkout_resolves_nested_kernel_sources_from_compiler_names(self):
        root = GUEST_TOOLS.parents[1]
        old = Path("kernel/lang/cupidc.cc")
        new = Path("src/kernel/lang/cupidc/cupidc.cc")
        self.assertEqual(guest_plan.checkout_names(root)[old], new)
        pairs = guest_plan.checkout_files(root, {old, new})
        self.assertEqual(pairs, [(new, new if (root / new).is_file() else old)])
        self.assertTrue((root / pairs[0][1]).is_file())

    def test_asset_paths_keep_one_copy_per_logical_input(self):
        root = GUEST_TOOLS.parents[1]
        names = guest_plan.checkout_names(root)
        expected = {
            Path(name): Path("src/assets/home") / name
            for name in ("image.bmp", "snail.bmp", "test.png", "file_example_JPG_1MB.jpg")
        }
        for name in ("LICENSE.liberation", "LiberationMono-Regular.ttf",
                     "LiberationSans-Regular.ttf", "LiberationSerif-Regular.ttf",
                     "NotoSansSymbols-Regular.ttf"):
            expected[Path("system/fonts") / name] = Path("src/assets/fonts") / name
        for name in ("big_pattern.asm", "fixtures.manifest", "hello.iso", "fixtures/big.bin",
                     "fixtures/gen_big.sh", "fixtures/jpeg_baseline_8x8.jpg",
                     "fixtures/long_named_file.txt", "fixtures/readme.txt", "fixtures/sub/nested.txt"):
            expected[Path("test_iso") / name] = Path("tests/fixtures/iso9660") / name
        self.assertEqual({key: names[key] for key in expected}, expected)
        sources = guest_plan.checkout_source_paths(root)
        extra = set(map(Path, (root / "bootstrap/host/extra-files.txt").read_text().splitlines()))
        for target in expected.values():
            self.assertNotEqual(target in sources, target in extra, target)
        pairs = guest_plan.checkout_files(root, set(expected) | set(expected.values()))
        self.assertEqual(len(pairs), len(expected))
        for target, source in pairs:
            self.assertTrue((root / source).is_file(), source)
            self.assertIn(target, expected.values())

        # The editable project also needs files that no kernel recipe opens.
        with tempfile.TemporaryDirectory() as directory, patch.multiple(
            guest_plan, write_homefs=DEFAULT, create_disk=DEFAULT,
        ) as calls:
            scratch = Path(directory)
            guest_plan.stage_installed_tree(
                scratch, root, scratch / "work.img", (), {Path("image.bmp")}, native_plan={},
            )
        entries = calls["write_homefs"].call_args.args[1]
        contents = dict(entries)
        self.assertEqual(len(contents), len(entries))
        for target, source in pairs:
            self.assertEqual(contents[f"project/{target.as_posix()}".encode()], (root / source).read_bytes())
        self.assertNotIn(b"project/image.bmp", contents)

    def test_checkout_rejects_ambiguous_or_escaping_names(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            mapping = root / "bootstrap/host/source-paths.txt"
            mapping.parent.mkdir(parents=True)
            for rows in ("a tests/other/x", "a src/../b",
                         "a src/x\nb src/x", "a src/x\na src/y", "b src/y\na src/x"):
                mapping.write_text(rows + "\n", encoding="ascii")
                with self.assertRaises(ValueError):
                    guest_plan.checkout_names(root)

    def test_source_exports_reject_invalid_inventory_paths(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest = root / guest_plan.CHECKOUT_INVENTORY
            manifest.parent.mkdir(parents=True)
            for contents in (b"../elsewhere.cc\n", b"C:/host.cc\n", b"dir\\host.cc\n", b"/host.cc\n",
                             b"src.cc\nsrc.cc\n", b"src.cc", b"\n"):
                with self.subTest(contents=contents), self.assertRaises(ValueError):
                    manifest.write_bytes(contents)
                    guest_plan.checkout_source_paths(root)

    def test_git_checkout_rejects_an_inventory_that_drops_tracked_sources(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            manifest = root / guest_plan.CHECKOUT_INVENTORY
            manifest.parent.mkdir(parents=True)
            (root / ".git").touch()
            manifest.write_bytes(b"toolchain/ctool.cc\n")
            expected = b"toolchain/ctool.cc\ntoolchain/cupiddis_main.cc\n"
            with patch.object(guest_plan, "tracked_checkout_inventory", return_value=expected):
                with self.assertRaisesRegex(ValueError, "differs from tracked sources"):
                    guest_plan.checkout_source_paths(root)


class BootImageTests(unittest.TestCase):
    def test_preinstalled_user_bin_is_a_directory_and_cannot_hide_a_file(self):
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / "homefs.sys"
            checkout.write_homefs(archive, (), user_bin=True)
            with self.assertRaisesRegex(ValueError, "bin is a directory"):
                checkout.homefs_files(archive.read_bytes(), {"bin"})
            with self.assertRaisesRegex(ValueError, "bin is a file"):
                checkout.write_homefs(archive, ((b"bin", b"user file"),), user_bin=True)

    def test_default_disk_uses_runtime_paths_for_both_guest_builds(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / "homefs.sys"
            stages = ["/hello.iso", "/wads/freedo~1.wad"]
            guest_plan.write_installed_tree(archive, root, (), (), {Path("cupidbuild.job"): b"plan"},
                                           [(path, path) for path in stages])
            with (patch.object(checkout, "read_homefs", return_value=archive.read_bytes()),
                  patch.object(checkout, "read_disk_file", return_value=b"asset") as read):
                files, _ = checkout.prepared_inputs(root / "disk", root)
            self.assertEqual([call.args[1] for call in read.call_args_list], stages)
            self.assertEqual(dict(files)[b"project/disk-assets"],
                             b"/disk/hello.iso\n/hello.iso\n/disk/wads/freedo~1.wad\n/wads/freedo~1.wad\n")

    def test_default_work_disk_republishes_the_installed_tools_from_guest_builds(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / "homefs.sys"
            stages = [("/hello.iso", "/hello.iso")]
            guest_plan.write_installed_tree(archive, root, (), (), {Path("cupidbuild.job"): b"plan"},
                                           stages, install_tools=True)
            with (patch.object(checkout, "read_homefs", return_value=archive.read_bytes()),
                  patch.object(checkout, "read_disk_file", return_value=b"asset") as read):
                files, assets = checkout.prepared_inputs(root / "disk", root)
            expected = guest_plan.work_disk_tool_sources()
            self.assertEqual([call.args[1] for call in read.call_args_list], [*expected, "/hello.iso"])
            self.assertEqual([asset.split(":")[-1] for asset in assets], [*expected, "/hello.iso"])
            manifest = dict(files)[b"project/bootstrap/guest/workdisk/publish/assets.lst"]
            self.assertEqual(manifest.decode().splitlines()[4:-2],
                             [field for path, source in expected.items() for field in (source, path)])
            self.assertEqual(dict(files)[b"project/disk-assets"], b"/disk/hello.iso\n/hello.iso\n")

    def test_reuse_guest_edits_and_back_up_dirty_disk_only_after_verified_refresh(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            worker = root / guest_plan.WORK_DISK_WORKER
            for path in (worker, root / "boot/boot.bin", root / "kernel/kernel.bin"):
                path.parent.mkdir(parents=True)
                path.write_bytes(b"binary")
            disk = root / "cupidos.img"
            home = root / "homefs.sys"
            home.write_bytes(b"source")
            files = {"/homefs.sys": home, "/b": worker}

            def create(image, *args, **options):
                self.assertEqual(options["disk_mib"], 384)
                image.write_bytes(home.read_bytes())

            def verify(image, path):
                return files[path].read_bytes()

            with (patch.object(boot_image, "create_disk", side_effect=create) as build,
                  patch.object(boot_image, "read_disk_file", side_effect=verify) as read,
                  patch.object(boot_image, "reusable", return_value=True)):
                boot_image.publish(root, disk, root, files)
                disk.write_bytes(b"guest edit")
                boot_image.publish(root, disk, root, files)
                self.assertEqual(build.call_count, 1)
                self.assertEqual(disk.read_bytes(), b"guest edit")
                home.write_bytes(b"host edit")
                read.side_effect = lambda *_: b"bad"
                with self.assertRaisesRegex(ValueError, "homefs.sys"):
                    boot_image.publish(root, disk, root, files)
                self.assertEqual(disk.read_bytes(), b"guest edit")
                self.assertFalse(list(root.glob("cupidos-saved-*.img")))
                read.side_effect = verify
                boot_image.publish(root, disk, root, files)
                self.assertEqual(disk.read_bytes(), b"host edit")
                worker.write_bytes(b"new tools")
                boot_image.publish(root, disk, root, files)
                self.assertEqual([p.read_bytes() for p in root.glob("cupidos-saved-*.img")], [b"guest edit"])


class GuestToolchainReferenceTests(unittest.TestCase):
    def test_first_generation_export_checks_all_products_before_replacing_snapshot(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            build = root / "build/guest-engine"
            build.mkdir(parents=True)
            (build / "cupidbuild-guest.elf").touch()
            for name in toolchain_project.tool_sources():
                (build / f"{name}-guest.elf").write_bytes(name.encode("ascii"))
            for source in toolchain_project.tool_sources()["cupidbuild"]:
                (build / Path(source).with_suffix(".o").name).write_bytes(source.encode("ascii"))

            for source in toolchain_project.USER_PROJECT_FILES:
                path = root / source
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(source.encode("ascii"))
            product_paths = toolchain_project.product_references(
                root, f"project/{toolchain_project.PROJECT_OUTPUT.as_posix()}")
            source_paths = {f"project/{name}": root / name for name in toolchain_project.USER_PROJECT_FILES}
            snapshot = root / "generation.sys"
            snapshot.write_bytes(b"previous checkpoint")
            completed = root / "complete.sys"
            files = {name.encode("ascii"): path.read_bytes() for name, path in (source_paths | product_paths).items()}
            product = next(iter(product_paths)).encode("ascii")
            with (patch.object(toolchain_project, "toolchain_project_files", return_value=frozenset()),
                  patch.multiple(toolchain_project, create_disk=DEFAULT, run=DEFAULT,
                                 read_homefs=DEFAULT) as calls, patch("builtins.print")):
                toolchain_project.write_homefs(completed, tuple((files | {product: b"wrong object"}).items()))
                calls["read_homefs"].return_value = completed.read_bytes()
                with self.assertRaises(ValueError):
                    toolchain_project.check(root, root, "qemu", 30, save_first_generation=snapshot)
                self.assertEqual(snapshot.read_bytes(), b"previous checkpoint")

                toolchain_project.write_homefs(completed, tuple(files.items()))
                calls["read_homefs"].return_value = completed.read_bytes()
                toolchain_project.check(root, root, "qemu", 30, save_first_generation=snapshot)

            self.assertEqual(snapshot.read_bytes(), completed.read_bytes())
            self.assertEqual(len(product_paths), 95)
            self.assertIn("exec /disk/b", calls["run"].call_args.args)
            self.assertNotIn("cc /disk/save.cc", calls["run"].call_args.args)

    def test_resumed_project_uses_the_selected_user_build_without_a_seed_worker(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            user_build = root / "reference products"
            user_build.mkdir()
            for name in ("hello", "ls", "cat"):
                (user_build / name).touch()
                (user_build / f"{name}.o").touch()
            project = root / toolchain_project.PROJECT_DIRECTORY
            project.mkdir(parents=True)
            for job in ("compiler", "cupidasm", "cupiddis", "cupidld", "cupidobj", "bad-asm", "bad-dis"):
                (project / f"check-{job}.job").touch()
            snapshot = root / "snapshot.sys"
            snapshot.write_bytes(b"first generation")
            with (patch.object(toolchain_project, "toolchain_project_files", return_value=frozenset()),
                  patch.multiple(toolchain_project, create_disk=DEFAULT, run=DEFAULT,
                                 compare_homefs_files=DEFAULT, read_homefs=DEFAULT) as calls,
                  patch.object(toolchain_project, "hosted_disassembly", return_value=b"report")):
                toolchain_project.check(root, root, "qemu", 30, snapshot, user_build=user_build)
            self.assertFalse(any(str(argument).endswith(":/b") for argument in calls["create_disk"].call_args.args))
            references = calls["compare_homefs_files"].call_args.args[1]
            for name in ("hello", "ls", "cat"):
                self.assertEqual(references[f"project/user/build/{name}.o"], user_build / f"{name}.o")
                self.assertEqual(references[f"project/user/build/{name}.elf"], user_build / name)
            self.assertEqual(references[f"project/{toolchain_project.PROJECT_OUTPUT.as_posix()}/hello-check.elf"],
                             user_build / "hello")

    def test_missing_user_references_fail_before_disk_creation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with patch.object(toolchain_project, "create_disk") as create_disk:
                with self.assertRaises(FileNotFoundError):
                    toolchain_project.check(root, root, "qemu", 30, root / "snapshot.sys", user_build=root)
            create_disk.assert_not_called()


class GuestCupidCorpusTests(unittest.TestCase):
    def test_include_only_ctxt_is_checked_through_notepad(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "src/apps/bin").mkdir(parents=True)
            notepad = root / "src/apps/bin/notepad.cc"
            notepad.write_text('#include "/lib/cupidc/notepad/ctxt.cc"\n', encoding="ascii")
            output = "BIN_CC_SRCS=bin/browser.cc bin/ctxt.cc bin/mv.cc bin/notepad.cc\n"
            with patch.object(cupid_corpus.subprocess, "check_output", return_value=output):
                self.assertEqual(cupid_corpus.embedded_sources(root), ("/bin/browser.cc", "/bin/mv.cc", "/bin/notepad.cc"))
                notepad.write_text("", encoding="ascii")
                with self.assertRaisesRegex(ValueError, "Notepad must compile"):
                    cupid_corpus.embedded_sources(root)

    def test_each_cupidscript_stays_within_the_sequence_limit(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            sources = tuple(f"/bin/example{index}.cc" for index in range(cupid_corpus.MAX_SEQUENCE + 1))
            stages, setup = cupid_corpus.write_batches(root, sources)
            self.assertEqual(len(stages), 2)
            self.assertEqual(len((root / "aot00.cup").read_text().splitlines()), cupid_corpus.MAX_SEQUENCE)
            self.assertEqual((root / "aot01.cup").read_text().strip(), "ccc /bin/example64.cc -o /tmp/p064.elf")
            self.assertRegex("[cupidc] AOT compile: /bin/example64.cc -> /tmp/p064.elf", setup[-1])

    def test_jit_extension_commands_require_the_demos_and_their_runtime_results(self):
        sources = tuple(source for source, _ in cupid_corpus.JIT_EXTENSION_RESULTS)
        setup = cupid_corpus.jit_extension_commands(sources)
        self.assertEqual(setup[1::4], [f"cc {source}" for source in sources])
        with self.assertRaisesRegex(ValueError, "feature8_reg_noreg.cc"):
            cupid_corpus.jit_extension_commands(tuple(source for source in sources if "reg_noreg" not in source))
        patterns = {source: re.compile(pattern, re.M | re.S)
                    for source, pattern in zip(sources, setup[3::4], strict=True)}
        top_level = patterns["/demos/cupidc/feature2_top_level.cc"]
        allocation = patterns["/demos/cupidc/feature7_new_del.cc"]
        begin = f"[cupidc] JIT compile: {sources[0]}\n"
        end = "[cupidc] JIT execution complete\n"
        answer = "[print_int] num=42 (hex)\n"
        allocation_begin = f"[cupidc] JIT compile: {sources[3]}\n"
        simd_begin = "[cupidc] JIT compile: /demos/cupidc/feature14_simd.cc\n"
        wide_begin = "[cupidc] JIT compile: /demos/cupidc/feature24_widetypes.cc\n"
        wide_pattern = patterns["/demos/cupidc/feature24_widetypes.cc"]
        for failure, success, pattern in (
            (begin + answer + end, begin + answer + answer + end, top_level),
            (allocation_begin + "feature7_new_del: FAIL\n" + end,
             allocation_begin + "feature7_new_del: PASS\n" + end, allocation),
            (simd_begin + "PASS feature13_double\n" + end,
             simd_begin + "PASS feature14_simd\n" + end, patterns["/demos/cupidc/feature14_simd.cc"]),
            (wide_begin + "FAIL feature24_widetypes\n" + end,
             wide_begin + "PASS feature24_widetypes\n" + end, wide_pattern),
        ):
            self.assertNotRegex(failure, pattern)
            self.assertRegex(success, pattern)
            self.assertRegex(success.replace("\n", "\r\n"), pattern)

    def test_aot_extension_commands_require_the_saved_demo_result_and_exit(self):
        sources = ("/bin/browser.cc", "/demos/cupidc/feature16_asm_fpu.cc", "/demos/cupidc/feature12_float.cc",
                   "/demos/cupidc/feature13_derived_aot.cc", "/demos/cupidc/feature14_simd.cc",
                   "/demos/cupidc/feature13_double.cc", "/demos/cupidc/feature24_widetypes.cc",
                   "/demos/cupidc/feature2_top_level.cc", "/demos/cupidc/feature3_class.cc",
                   "/demos/cupidc/feature7_new_del.cc", "/demos/cupidc/feature8_reg_noreg.cc")
        setup = cupid_corpus.aot_extension_commands(sources)
        self.assertEqual(setup[1::4], ["exec /tmp/p002.elf", "exec /tmp/p003.elf",
                                      "exec /tmp/p005.elf", "exec /tmp/p004.elf",
                                      "exec /tmp/p001.elf", "exec /tmp/p006.elf",
                                      "exec /tmp/p007.elf", "exec /tmp/p008.elf",
                                      "exec /tmp/p009.elf", "exec /tmp/p010.elf"])
        with self.assertRaisesRegex(ValueError, "feature12_float.cc"):
            cupid_corpus.aot_extension_commands(tuple(source for source in sources if source != "/demos/cupidc/feature12_float.cc"))
        patterns = {command.removeprefix("exec "): re.compile(pattern, re.M | re.S)
                    for command, pattern in zip(setup[1::4], setup[3::4], strict=True)}
        double_result = patterns["/tmp/p003.elf"]
        double_run = ('[elf] Loaded /tmp/p003.elf as PID 18 at 0x1100000\n'
                      '[feature13-derived-aot] PASS score=41 once=2 zero=0x80000000\n'
                      '[PROCESS] PID 18 "/tmp/p003.elf" exiting\n')
        self.assertRegex(double_run, double_result)
        self.assertNotRegex(double_run.replace("once=2", "once=3"), double_result)
        repl_pattern = patterns["/tmp/p005.elf"]
        repl_run = ('[elf] Loaded /tmp/p005.elf as PID 21 at 0x1100000\n'
                    'PASS feature13_double\n[PROCESS] PID 21 "/tmp/p005.elf" exiting\n')
        self.assertRegex(repl_run, repl_pattern)
        self.assertNotRegex(repl_run.replace("PASS", "FAIL"), repl_pattern)
        pattern = patterns["/tmp/p001.elf"]
        good = ('[elf] Loaded /tmp/p001.elf as PID 19 at 0x1100000\n'
                'PASS feature16_asm_fpu\n[PROCESS] PID 19 "/tmp/p001.elf" exiting\n')
        self.assertRegex(good, pattern)
        self.assertNotRegex(good.replace("PASS", "FAIL"), pattern)
        self.assertNotRegex(good.replace("PID 19 \"", "PID 99 \""), pattern)
        wide_pattern = patterns["/tmp/p006.elf"]
        wide_run = ('[elf] Loaded /tmp/p006.elf as PID 20 at 0x1100000\n'
                    'PASS feature24_widetypes\n[PROCESS] PID 20 "/tmp/p006.elf" exiting\n')
        self.assertRegex(wide_run, wide_pattern)
        self.assertNotRegex(wide_run.replace("PASS", "FAIL"), wide_pattern)
        answer = "[print_int] num=42 (hex)\n"
        for index, result, incorrect in (
            (7, answer + answer, answer),
            (8, "[print_int] num=25 (hex)\n", "[print_int] num=24 (hex)\n"),
            (9, "feature7_new_del: PASS\n", "feature7_new_del: FAIL\n"),
            (10, answer, answer.replace("42", "41")),
        ):
            path = f"/tmp/p{index:03}.elf"
            pattern = patterns[path]
            loaded = f"[elf] Loaded {path} as PID 23 at 0x1100000\n"
            exited = f'[PROCESS] PID 23 "{path}" exiting\n'
            with self.subTest(path=path):
                self.assertRegex(loaded + result + exited, pattern)
                self.assertNotRegex(loaded + incorrect + exited, pattern)
                self.assertNotRegex(loaded + result, pattern)

    def test_expected_browser_fragments_follow_nested_includes(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            browser = root / "src/apps/bin/browser"
            browser.mkdir(parents=True)
            (browser.parent / "browser.cc").write_text('#include "browser/main.cc"\n', encoding="ascii")
            (browser / "main.cc").write_text('#include "layout.cc"\n', encoding="ascii")
            (browser / "layout.cc").touch()
            self.assertEqual(cupid_corpus.browser_fragment_count(root), 2)
            (browser / "orphan.cc").touch()
            with self.assertRaisesRegex(ValueError, "orphan.cc"):
                cupid_corpus.browser_fragment_count(root)

    def test_transcript_requires_each_source_and_reports_invalid_output_by_name(self):
        sources = ("/bin/browser.cc", "/bin/ls.cc")
        good = ("[cupidc] AOT compile: /bin/browser.cc -> /tmp/p000.elf\n"
                "[cupidc] Wrote ELF: /tmp/p000.elf (total=6464692 bytes)\n"
                "[cupidc] AOT compile: /bin/ls.cc -> /tmp/p001.elf\n"
                "[cupidc] Wrote ELF: /tmp/p001.elf (total=512 bytes)\n"
                "[cupid-corpus] mv verified\n"
                "[cupid-corpus] checked=2 valid=2\n")
        cupid_corpus.verify_transcript(good, sources)
        with self.assertRaisesRegex(ValueError, "did not finish writing /bin/browser.cc"):
            cupid_corpus.verify_transcript(good.replace("Wrote ELF:", "Cannot finish ELF:", 1), sources)
        with self.assertRaisesRegex(ValueError, "requested order"):
            cupid_corpus.verify_transcript(good + "[cupidc] Wrote ELF: /tmp/p001.elf (repeat)\n", sources)
        failed = good.replace("checked=2 valid=2", "invalid output index=1\n[cupid-corpus] checked=2 valid=1")
        with self.assertRaisesRegex(ValueError, "/bin/ls.cc"):
            cupid_corpus.verify_transcript(failed, sources)
        with self.assertRaisesRegex(ValueError, "differ from the embedded source list"):
            cupid_corpus.verify_transcript(good.replace("/tmp/p001.elf", "/tmp/p002.elf"), sources)
        with self.assertRaisesRegex(ValueError, "did not verify the moved file"):
            cupid_corpus.verify_transcript(good.replace("[cupid-corpus] mv verified\n", ""), sources)


class GuestProfileInputTests(unittest.TestCase):
    def test_mixed_case_sources_have_one_order_for_homefs_and_iso(self):
        names = ("lib/a.cc", "lib/Z.h", "app.cc")
        expected = ("lib", "app.cc", "lib/Z.h", "lib/a.cc")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "lib").mkdir()
            for name in names:
                (root / name).write_bytes(name.encode("ascii"))
            snapshots = []
            for kind in (PureWindowsPath, PurePosixPath):
                members = tuple(map(kind, names))
                self.assertEqual(guest_plan.iso_members(members), expected)
                with patch.object(guest_plan, "create_disk"):
                    guest_plan.stage_installed_tree(root, root, root / "disk.img", (), members, native_plan={})
                snapshots.append((root / "homefs.sys").read_bytes())
            self.assertEqual(snapshots[0], snapshots[1])

    def test_profile_reads_shared_headers_once_and_checks_each_selected_source(self):
        sources = {"a.cc": "fixture", "b.cc": "fixture"}
        with (tempfile.TemporaryDirectory() as directory,
              patch.dict(profiles.COMPILER_PROFILE_ARGUMENTS, fixture=("-I", "/include")),
              patch.dict(profiles.COMPILER_PROFILE_SOURCES, fixture=tuple(sources))):
            root = Path(directory).resolve()
            headers = root / "include"
            headers.mkdir()
            header = headers / "shared.h"
            header.write_bytes(b"")
            for name in sources:
                (root / name).write_bytes(b"")
            with patch.object(profiles, "_profile_header_paths", wraps=profiles._profile_header_paths) as scan:
                self.assertEqual(profiles.project_input_paths(root, sources), {header, root / "a.cc", root / "b.cc"})
                scan.assert_called_once_with(root, "fixture")
            added = headers / "extra.inc"
            added.write_bytes(b"")
            self.assertIn(added, profiles.project_input_paths(root, sources))
            (root / "b.cc").unlink()
            with self.assertRaisesRegex(KernelCompileError, "b.cc"):
                profiles.project_input_paths(root, sources)


class GuestReleaseRuntimeTests(unittest.TestCase):
    def test_notepad_stages_the_launcher_and_reads_the_saved_edit_from_a_copy(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "release.img"
            image.write_bytes(b"checked release")

            def run_check(program, *arguments):
                private_image = Path(arguments[arguments.index("--image") + 1])
                self.assertNotEqual(private_image, image)
                self.assertEqual(private_image.read_bytes(), b"checked release")
                if program == "tools/hostbuild.py":
                    self.assertEqual(arguments[0], "stage")
                    fixture = Path(arguments[-2].removesuffix(":/np.txt"))
                    self.assertEqual(fixture, iso_fixture_root(release_runtime.ROOT) / "fixtures/readme.txt")
                    launch_path = Path(arguments[-1].removesuffix(":/np.cc"))
                    launcher = launch_path.read_text(encoding="ascii")
                    self.assertIn('vfs_copy_file("/disk/np.txt", "/home/npcheck.txt") != 22', launcher)
                    self.assertIn('notepad_open_file("/home/npcheck.txt");', launcher)
                else:
                    self.assertEqual(arguments[arguments.index("--command") + 1], "cc /disk/np.cc")
                    self.assertIn("ctrl-s", arguments)
                    failure = arguments[arguments.index("--failure-pattern") + 1]
                    self.assertRegex("[release-notepad] fixture copy failed", failure)

            def compare_saved(payload, references):
                self.assertEqual(payload, b"snapshot")
                self.assertEqual(references["npcheck.txt"].read_bytes(), b"edit saved 42")

            with (
                patch.object(release_runtime, "run", side_effect=run_check) as run,
                patch.object(release_runtime, "read_homefs", return_value=b"snapshot"),
                patch.object(release_runtime, "compare_homefs_files", side_effect=compare_saved) as compare,
            ):
                release_runtime.check_notepad(image, ("smoke",), Path("logs"))
            self.assertEqual([call.args[0] for call in run.call_args_list], ["tools/hostbuild.py", "smoke"])
            compare.assert_called_once()
            self.assertEqual(image.read_bytes(), b"checked release")

    def test_doom_requires_the_checked_wad_and_a_complete_timedemo(self):
        with patch.object(release_runtime, "run") as run:
            release_runtime.check_doom(Path("release.img"), ("smoke",), Path("logs"))

        arguments = run.call_args.args
        self.assertEqual(arguments[arguments.index("--command") + 1], "doom -timedemo demo1")
        success = re.compile(arguments[arguments.index("--success-pattern") + 1], re.DOTALL)
        failure = re.compile(arguments[arguments.index("--failure-pattern") + 1])
        trace = ("doom: using IWAD /disk/wads/freedo~1.wad\n"
                 "timed 7117 gametics in 48970 realtics\n[doom] returned to shell\n")
        self.assertRegex(trace, success)
        self.assertNotRegex(trace.replace("freedo~1", "other"), success)
        self.assertNotRegex(trace.replace(".wad", ".wad.bak"), success)
        self.assertNotRegex(trace.replace("7117", "711"), success)
        self.assertNotRegex(trace.split("[doom]")[0], success)
        self.assertRegex("doom: no WAD found in /disk/wads/ or /home/doom/.", failure)
        self.assertRegex("IWAD file '/disk/wads/freedo~1.wad' not found!", failure)


class GuestSourcePlanTests(unittest.TestCase):
    def setUp(self):
        self.root = Path("production")
        self.objects = [
            "kernel/doom/play.o",
            "bin/readme.o",
            "src/kernel/smp/smp_trampoline.o",
            "kernel/core/isr.o",
            "kernel/core/main.o",
            "kernel/util/bin_programs_gen.o",
            "kernel/cpu/ksyms_data.o",
        ]
        self.install = "kernel/util/bin_programs_gen.cc"
        mocks = patch.multiple(
            guest_plan,
            ASSEMBLY_SOURCES={"isr": "kernel/core/isr.asm"},
            SOURCE_PROFILES={
                "kernel/core/main.cc": "kernel",
                "kernel/doom/play.cc": "doom",
            },
            production_objects=lambda root: self.objects,
            production_assets=lambda root: {"bin/readme.o": ("bin/readme.txt", "wrap")},
            installation_jobs=lambda root: {self.install: f"/home/{self.install}\nbin\n".encode("ascii")},
            project_input_paths=lambda root, sources: {
                path for source in sources for path in (root / source, root / Path(source).with_suffix(".h"))
            },
            profile_options=lambda profile: (f"define {profile}",),
        )
        mocks.start()
        self.addCleanup(mocks.stop)

    def test_source_mounts_and_link_order_match_in_both_output_modes(self):
        persistent, inputs, references = guest_plan.source_plan(self.root, False)
        temporary, temporary_inputs, temporary_references = guest_plan.source_plan(self.root, True)
        self.assertEqual(inputs, temporary_inputs)
        self.assertEqual(inputs[0][0], self.root)
        self.assertIn("kernel/doom", inputs[0][1])
        self.assertNotIn("kernel/doom/play.cc", inputs[0][1])
        self.assertEqual(inputs[1], (self.root / "kernel/doom", ("play.cc", "play.h")))
        self.assertEqual(inputs[2], (self.root, ("bin", "bin/readme.txt")))

        for steps, directory in ((persistent, "/home"), (temporary, "/tmp")):
            requests = {name: (operation, contents) for operation, name, contents in steps}
            link_order = [f"{directory}/i{index:03}.o" for index in range(len(self.objects) - 1)]
            self.assertEqual(
                requests[b"kernel.job"],
                ("kernel", guest_plan.job_contents(*link_order)),
            )
            self.assertEqual(
                requests[b"a0.job"],
                ("assemble", guest_plan.job_contents("/src/kernel/core/isr.asm", link_order[3])),
            )
            self.assertEqual(
                requests[b"source1.job"],
                ("compile-list", guest_plan.job_contents(
                    "define doom", "sources", "/kernel/doom/play.cc", link_order[0])),
            )
            self.assertEqual(
                requests[b"asset0.job"],
                ("asset-list", guest_plan.job_contents("wrap", "/plan/assets", "/bin/readme.txt", link_order[1])),
            )

        self.assertEqual(references["i000.o"], self.root / self.objects[0])
        install_name = Path(self.install).name
        self.assertEqual(references[install_name], self.root / self.install)
        self.assertEqual(set(temporary_references), {"smp.bin", install_name})
        self.assertIn("kernel/cpu/ksyms.h", inputs[0][1])
        self.assertIn("src/boot/boot.asm", inputs[0][1])
        self.assertIn("link.ld", inputs[0][1])

    def test_missing_source_job_fails_before_creating_media(self):
        self.objects.insert(0, "kernel/missing.o")
        with self.assertRaisesRegex(ValueError, "no guest source job for kernel/missing[.]o"):
            guest_plan.source_plan(self.root, False)

    def test_installed_tree_keeps_logical_source_names_and_link_order(self):
        steps, inputs, references = guest_plan.source_plan(self.root, True, installed_tree=True)
        _, media_inputs, media_references = guest_plan.source_plan(self.root, True)
        self.assertEqual(inputs, media_inputs)
        self.assertEqual(references, {f"project/build/{name}": path for name, path in media_references.items()})
        requests = {name: data for _, name, data in steps}
        self.assertEqual(requests[b"source1.job"], guest_plan.job_contents(
            "root .", "define doom", "sources", "/kernel/doom/play.cc", "/tmp/i000.o",
        ))
        self.assertEqual(requests[b"asset0.job"], guest_plan.job_contents(
            "wrap", "/home/project", "/bin/readme.txt", "/tmp/i001.o",
        ))
        self.assertIn(b"include /home/project/kernel/fs\n", requests[b"install0.job"])
        self.assertTrue(requests[b"install0.job"].startswith(b"/home/project/build/"))
        self.assertTrue(requests[b"a0.job"].startswith(b"/home/project/kernel/core/isr.asm\n"))
        self.assertEqual(requests[b"kernel.job"], guest_plan.job_contents(
            "root .", "output build",
            *(f"/tmp/i{index:03}.o" for index in range(len(self.objects) - 1)),
        ))
        complete, complete_inputs, complete_references = guest_plan.source_plan(
            self.root, True, installed_tree=True, image_mib=32,
        )
        self.assertEqual(complete_inputs, inputs)
        self.assertEqual(complete_references, references)
        self.assertEqual(complete[:-1], steps[:-1])
        self.assertEqual(complete[-1][2], guest_plan.job_contents(
            "root .", "output build", "image 32",
            *(f"/tmp/i{index:03}.o" for index in range(len(self.objects) - 1)),
        ))
        staged, staged_inputs, staged_references = guest_plan.source_plan(
            self.root, True, installed_tree=True, image_mib=32, stage_assets=True,
        )
        self.assertEqual(staged_inputs, inputs)
        self.assertEqual(staged_references, references)
        self.assertEqual(staged[:-1], steps[:-1])
        self.assertEqual(staged[-1][2], complete[-1][2].replace(
            b"image 32\n", b"image 32\nstage disk-assets\n",
        ))
        _, _, persistent = guest_plan.source_plan(self.root, False, installed_tree=True)
        self.assertEqual(persistent["project/build/i000.o"], self.root / self.objects[0])

    def test_installed_tree_stages_editable_plan_and_source_in_homefs(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            source = Path("kernel/main.cc")
            (scratch / source.parent).mkdir()
            (scratch / source).write_bytes(b"int main(void) { return 0; }\n")
            steps = (("compile-list", b"sources.job", b"root .\nsources\n"),)
            with patch.multiple(guest_plan, write_homefs=DEFAULT, create_disk=DEFAULT) as calls:
                image = scratch / "build.img"
                guest_plan.stage_installed_tree(scratch, scratch, image, steps, {source})
            _, entries = calls["write_homefs"].call_args.args
            self.assertEqual(dict(entries), {
                b"project/cupidbuild.job": b"mkdir\nbuild\ncompile-list\njobs/00/sources.job\n",
                b"project/jobs/00/sources.job": steps[0][2],
                b"project/kernel/main.cc": (scratch / source).read_bytes(),
            })
            self.assertEqual(calls["create_disk"].call_args.args[-1],
                             f"{guest_plan.BUILD / 'cupidbuild-guest.elf'}:/b")

    def test_native_checkout_includes_the_user_and_toolchain_projects(self):
        tools = {Path("bootstrap/guest/selfhost/cupidbuild.job"), Path("toolchain/ctool.cc")}
        checkout = {Path("toolchain/cupiddis_main.cc"), guest_plan.CHECKOUT_INVENTORY}
        with (patch.object(guest_plan, "source_plan", return_value=((), (), {})),
              patch.object(guest_plan, "native_plan_files", return_value={}),
              patch.object(guest_plan, "checkout_source_paths", return_value=checkout),
              patch.object(guest_plan, "toolchain_project_files", return_value=tools) as project_files,
              patch.object(guest_plan, "stage_installed_tree") as stage):
            guest_plan.prepare_installed_tree(Path("scratch"), self.root, Path("disk.img"), True,
                                              image_mib=200, image_assets=(), native_project=True)
        project_files.assert_called_once_with(self.root)
        self.assertEqual(stage.call_args.args[4], tools | checkout | set(map(Path, guest_plan.USER_PROJECT_FILES))
                         | {Path("bootstrap/guest/TOOLS.CTXT"), *guest_plan.WORK_DISK_FILES})

    def test_next_work_disk_lists_its_own_sources_and_every_release_asset(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            (root / "edited.cc").write_bytes(b"checkout bytes")
            stages = (guest_plan.StageFile(root / "iso", "/hello.iso"), guest_plan.StageFile(root / "wad", "/wads/d.wad"))
            with patch.multiple(guest_plan, write_homefs=DEFAULT, create_disk=DEFAULT) as calls:
                guest_plan.stage_installed_tree(root, root, root / "disk", (),
                                                (Path("edited.cc"), Path("cupidbuild.job")),
                                                native_plan={Path("cupidbuild.job"): b"plan"}, image_assets=stages)
            entries = dict(calls["write_homefs"].call_args.args[1])
            self.assertIn(f"{root / 'build/guest-engine/cupidbuild-guest.elf'}:/b",
                          calls["create_disk"].call_args.args)
            directory = b"project/bootstrap/guest/workdisk/"
            members = entries[directory + b"files.lst"].splitlines()
            self.assertEqual([b"project/" + path for path in members], list(entries))
            self.assertEqual(entries[directory + b"publish/assets.lst"].splitlines(), [
                b"/home/project/build/checkout.sys", b"/homefs.sys",
                b"/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf", b"/b",
                b"/disk/release/a0", b"/release/a0", b"/disk/release/a1", b"/release/a1",
            ])

    def test_work_disk_checker_rejects_a_plan_that_reuses_the_seed_worker(self):
        with tempfile.TemporaryDirectory() as temporary:
            scratch = Path(temporary)
            archive = scratch / "homefs.sys"
            assets, inventory = guest_plan.work_disk_inventory([], [])
            original = b"/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf"
            checkout.write_homefs(archive, ((assets[0], assets[1].replace(original, b"/disk/b")), inventory))
            with patch.object(checkout, "read_homefs", return_value=archive.read_bytes()):
                with self.assertRaisesRegex(ValueError, "rebuilt worker"):
                    checkout.prepared_inputs(scratch / "disk.img", scratch)

    def test_next_work_disk_boot_fails_promptly_on_a_build_error(self):
        with patch.object(checkout, "run") as run:
            checkout.boot_user_project(Path("scratch"), Path("work.img"), ("smoke",))
        args = run.call_args.args
        setup = [args[index + 1] for index, value in enumerate(args) if value == "--setup-command"]
        self.assertEqual(setup, ["cd /home/project", "cd src/user", "exec /disk/b"])
        failure = args[args.index("--failure-pattern") + 1]
        self.assertRegex("[cupidbuild-guest] invalid request file: /home/cupidbuild.job", failure)
        self.assertRegex("[exec] Cannot open /home/project/src/user/build/hello.elf", failure)

    def test_work_disk_fixed_point_runs_the_rebuilt_worker_and_checks_all_disk_bytes(self):
        for rebuilt in (b"checked disk", b"checked disK"):
            with self.subTest(rebuilt=rebuilt), tempfile.TemporaryDirectory() as directory:
                scratch = Path(directory)
                source = scratch / "source.img"
                source.write_bytes(b"checked disk")
                reference = scratch / "hosted.img"
                reference.write_bytes(b"preserved release")

                def export(disk, name, out):
                    self.assertEqual(disk, scratch / "build.img")
                    if name == "/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf":
                        self.assertEqual(out, scratch / "rebuilt-cupidbuild.elf")
                        self.assertEqual(run.call_count, 1)
                        out.write_bytes(b"checked worker")
                        return
                    if name == "/home/project/build/cupidos.img":
                        self.assertEqual(out, scratch / "release.img")
                        self.assertEqual(run.call_count, 2)
                        out.write_bytes(b"preserved release")
                        return
                    self.assertEqual(name, "/home/project/build/work.img")
                    out.write_bytes(rebuilt)
                    # A shallow size-and-time comparison would accept the changed byte.
                    stamp = source.stat().st_mtime_ns
                    os.utime(out, ns=(stamp, stamp))

                with (patch.object(checkout, "run") as run,
                      patch.object(checkout, "read_disk_file", return_value=b"checked worker") as read_worker,
                      patch.object(checkout, "export_file", side_effect=export),
                      patch.object(checkout, "boot_user_project") as boot):
                    if rebuilt == source.read_bytes():
                        checkout.check_fixed_point(
                            scratch, source, "qemu", 75, key_pause=3.0, reference_release=reference,
                        )
                        boot.assert_called_once()
                        smoke = boot.call_args.args[2]
                        self.assertEqual(smoke[smoke.index("--key-pause") + 1], "3.0")
                    else:
                        with self.assertRaisesRegex(ValueError, "differs from the starting disk"):
                            checkout.check_fixed_point(scratch, source, "qemu", 75)
                        boot.assert_not_called()
                read_worker.assert_called_once_with(source, "/b")
                commands = [args[args.index("--command") + 1] for args, _ in run.call_args_list]
                self.assertEqual(commands, ["exec /disk/b", "exec bootstrap/guest/selfhost/build/cupidbuild.elf",
                                            "exec ../../selfhost/build/cupidbuild.elf"])
                publish = run.call_args_list[2].args
                self.assertIn("exec ../selfhost/build/cupidbuild.elf", publish)
                self.assertIn("rm /home/project/build/cupidos.img", publish)
                self.assertEqual((scratch / "release.img").read_bytes(), b"preserved release")
                pause = "3.0" if rebuilt == source.read_bytes() else "0.85"
                for call in run.call_args_list:
                    args = call.args
                    self.assertEqual(args[args.index("--image") + 1], str(scratch / "build.img"))
                    self.assertEqual(args[args.index("--key-pause") + 1], pause)
                    self.assertIn("--timings", args)
                self.assertEqual(source.read_bytes(), b"checked disk")

    def test_repeat_image_check_rejects_a_changed_tail_with_the_same_timestamp(self):
        with tempfile.TemporaryDirectory() as directory:
            left = Path(directory) / "original"
            right = Path(directory) / "produced"
            data = bytes(1024 * 1024) + b"x"
            left.write_bytes(data)
            right.write_bytes(data)
            stamp = right.stat()
            self.assertTrue(checkout.same_image(left, right))
            right.write_bytes(data[:-1] + b"y")
            os.utime(right, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
            self.assertFalse(checkout.same_image(left, right))
            right.write_bytes(data[:-1])
            self.assertFalse(checkout.same_image(left, right))

    def test_checkout_phase_counts_only_completed_homefs_writes(self):
        with tempfile.TemporaryDirectory() as directory:
            log = Path(directory) / "release.log"
            log.write_bytes(b"[homefs] flushed 1234 bytes to HOMEFS.SYS\r\n"
                            b"[homefs] flush failed rc=-1 size=55\n"
                            b"[homefs] flushed 1 bytes to HOMEFS.SYS\n")
            with patch.object(checkout.time, "monotonic", return_value=15.5), patch("sys.stdout", new=StringIO()) as out:
                checkout.report_phase("release", 12, log)
            self.assertIn("release took 3.5s, 2 HomeFS saves, 1,235 bytes", out.getvalue())

    def test_work_disk_fixed_point_stops_if_the_rebuilt_worker_differs(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "source.img"
            source.write_bytes(b"checked disk")

            def export(disk, name, output):
                self.assertEqual(disk, scratch / "build.img")
                self.assertEqual(name, "/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf")
                output.write_bytes(b"fresh worker")

            with (patch.object(checkout, "run") as run,
                  patch.object(checkout, "read_disk_file", return_value=b"stale worker"),
                  patch.object(checkout, "export_file", side_effect=export),
                  patch.object(checkout, "boot_user_project") as boot):
                with self.assertRaisesRegex(ValueError, "rebuilt CupidBuild differs from /b"):
                    checkout.check_fixed_point(scratch, source, "qemu", 75)
            run.assert_called_once()
            boot.assert_not_called()
            self.assertEqual((scratch / "rebuilt-cupidbuild.elf").read_bytes(), b"fresh worker")
            self.assertEqual(source.read_bytes(), b"checked disk")

    def test_checkout_cli_gives_the_fixed_point_a_longer_default_timeout(self):
        for options, expected, long_run in (
            (["--fixed-point", "source.img"], 14400, True),
            (["--source-disk", "source.img"], 3600, False),
            (["--fixed-point", "source.img", "--timeout", "75"], 75, True),
            (["--source-disk", "source.img", "--timeout", "75"], 75, False),
        ):
            with self.subTest(options=options):
                with (patch.object(checkout, "check_fixed_point") as fixed_point,
                      patch.object(checkout, "check_guest") as publish):
                    checkout.main(options)
                if long_run:
                    self.assertEqual(fixed_point.call_args.args[3], expected)
                    publish.assert_not_called()
                else:
                    self.assertEqual(publish.call_args.args[3], expected)
                    fixed_point.assert_not_called()

    def test_checkout_cli_rejects_invalid_timeouts_before_launching_qemu(self):
        for timeout in ("0", "-1", "nan", "inf"):
            with self.subTest(timeout=timeout):
                with (patch.object(sys, "stderr"),
                      patch.object(checkout, "check_fixed_point") as fixed_point,
                      self.assertRaises(SystemExit) as result):
                    checkout.main(["--fixed-point", "source.img", "--timeout", timeout])
                self.assertEqual(result.exception.code, 2)
                fixed_point.assert_not_called()

    def test_checkout_cli_accepts_a_reference_for_a_fixed_point(self):
        with tempfile.TemporaryDirectory() as directory:
            reference = Path(directory) / "hosted.img"
            reference.touch()
            with patch.object(checkout, "check_fixed_point") as fixed_point:
                checkout.main(["--fixed-point", "source.img", "--reference-release", str(reference)])
            self.assertEqual(fixed_point.call_args.kwargs["reference_release"], reference)

    def test_checkout_cli_requires_a_reference_file_and_a_fixed_point(self):
        with tempfile.TemporaryDirectory() as directory:
            reference = Path(directory) / "hosted.img"
            for mode, diagnostic in (
                ("--fixed-point", "requires an existing hosted image file"),
                ("--source-disk", "requires --fixed-point"),
            ):
                with self.subTest(mode=mode):
                    output = StringIO()
                    with (patch.object(sys, "stderr", output),
                          patch.object(checkout, "check_fixed_point") as fixed_point,
                          patch.object(checkout, "check_guest") as publish,
                          self.assertRaises(SystemExit) as result):
                        checkout.main([mode, "source.img", "--reference-release", str(reference)])
                    self.assertEqual(result.exception.code, 2)
                    self.assertIn(diagnostic, output.getvalue())
                    fixed_point.assert_not_called()
                    publish.assert_not_called()
                reference.touch()

    def test_work_disk_fixed_point_stops_if_the_exported_release_differs(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "source.img"
            source.write_bytes(b"checked disk")
            reference = scratch / "hosted.img"
            reference.write_bytes(b"preserved release")

            def export(disk, name, output):
                if name == "/home/project/bootstrap/guest/selfhost/build/cupidbuild.elf":
                    output.write_bytes(b"checked worker")
                    return
                self.assertEqual(name, "/home/project/build/cupidos.img")
                output.write_bytes(b"preserved releasE")
                stamp = reference.stat().st_mtime_ns
                os.utime(output, ns=(stamp, stamp))

            with (patch.object(checkout, "run") as run,
                  patch.object(checkout, "read_disk_file", return_value=b"checked worker"),
                  patch.object(checkout, "export_file", side_effect=export) as export_file,
                  patch.object(checkout, "boot_user_project") as boot):
                with self.assertRaisesRegex(ValueError, "differs from the hosted image"):
                    checkout.check_fixed_point(scratch, source, "qemu", 75, reference_release=reference)
            self.assertEqual(run.call_count, 2)
            self.assertEqual(export_file.call_count, 2)
            boot.assert_not_called()
            self.assertEqual((scratch / "release.img").read_bytes(), b"preserved releasE")
            self.assertEqual(reference.read_bytes(), b"preserved release")

    def test_work_disk_fixed_point_keeps_the_guest_release_if_export_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            scratch = Path(directory)
            source = scratch / "source.img"
            source.write_bytes(b"checked disk")
            with (patch.object(checkout, "run") as run,
                  patch.object(checkout, "check_rebuilt_worker") as check_worker,
                  patch.object(checkout, "export_file", side_effect=OSError("export failed")) as export,
                  patch.object(checkout, "boot_user_project") as boot):
                with self.assertRaisesRegex(OSError, "export failed"):
                    checkout.check_fixed_point(scratch, source, "qemu", 75)
            self.assertEqual(run.call_count, 2)
            check_worker.assert_called_once()
            export.assert_called_once_with(
                scratch / "build.img", "/home/project/build/cupidos.img", scratch / "release.img",
            )
            boot.assert_not_called()
            self.assertEqual(source.read_bytes(), b"checked disk")

    def test_installed_tree_stages_disk_manifest_and_payload(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            image = root / "build.img"
            iso = root / "hello.iso"
            iso.write_bytes(b"iso payload")
            with patch.multiple(guest_plan, write_homefs=DEFAULT, create_disk=DEFAULT) as calls:
                guest_plan.stage_installed_tree(
                    root, root, image, (), (), image_assets=(guest_plan.StageFile(iso, "/hello.iso"),),
                )
        _, entries = calls["write_homefs"].call_args.args
        self.assertEqual(dict(entries)[b"project/disk-assets"], b"/disk/release/a0\n/hello.iso\n")
        self.assertNotIn(b"iso payload", dict(entries).values())
        self.assertEqual(calls["create_disk"].call_args.args[-1], f"{iso}:/release/a0")

    def test_new_work_disk_can_use_an_empty_build_tree(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            destination = root / "build/guest-engine/checkout.img"
            with patch.object(guest_plan, "prepare_installed_tree", side_effect=ValueError("bad plan")):
                with self.assertRaisesRegex(ValueError, "bad plan"):
                    guest_plan.save_work_disk(destination, root, True, image_mib=200, image_assets=())
            self.assertEqual(list(destination.parent.iterdir()), [])

    def test_saved_work_disk_checks_the_checkout_before_replacing_an_existing_disk(self):
        with tempfile.TemporaryDirectory() as temporary:
            folder = Path(temporary)
            output = folder / "output"
            output.mkdir()
            destination = output / "checkout.img"
            destination.write_bytes(b"previous image")
            asset = guest_plan.StageFile(folder / "hello.iso", "/hello.iso")
            asset.source.write_bytes(b"release ISO")
            production = folder / "production"
            worker = production / guest_plan.WORK_DISK_WORKER
            worker.parent.mkdir(parents=True)
            worker.write_bytes(b"guest worker")
            tool_files = guest_plan.work_disk_tool_files(production)
            for tool in tool_files.values():
                tool.write_bytes(tool.name.encode())
            staged = {"/homefs.sys": b"checkout", "/b": worker.read_bytes(),
                      **{path: tool.read_bytes() for path, tool in tool_files.items()},
                      "/release/a0": b"release ISO"}

            def prepare(scratch, root, image, temporary_objects, **options):
                self.assertEqual(scratch.parent, output)
                self.assertEqual(root, production)
                self.assertTrue(temporary_objects)
                self.assertEqual(options, {"image_mib": 200, "image_assets": (asset,),
                                           "native_project": True, "disk_mib": 384,
                                           "install_tools": True})
                self.assertEqual(destination.read_bytes(), b"previous image")
                (scratch / "homefs.sys").write_bytes(b"checkout")
                image.write_bytes(b"bootable disk")

            with patch.object(guest_plan, "prepare_installed_tree", side_effect=prepare):
                for path in staged:
                    damaged = {**staged, path: b"damaged"}
                    with self.subTest(path=path), patch.object(
                        guest_plan, "read_disk_file", side_effect=lambda image, name: damaged[name],
                    ), self.assertRaisesRegex(ValueError, re.escape(path)):
                        guest_plan.save_work_disk(destination, production, True, image_mib=200, image_assets=(asset,))
                    self.assertEqual(destination.read_bytes(), b"previous image")
                    self.assertEqual(list(output.iterdir()), [destination])

                with patch.object(guest_plan, "read_disk_file", side_effect=lambda image, name: staged[name]):
                    guest_plan.save_work_disk(destination, production, True, image_mib=200, image_assets=(asset,))
                self.assertEqual(destination.read_bytes(), b"bootable disk")
                self.assertEqual(list(output.iterdir()), [destination])

    def test_installed_tree_counts_directory_creation_toward_plan_limit(self):
        steps = tuple(("compile", f"source{i}.job".encode("ascii"), b"") for i in range(512))
        with patch.multiple(guest_plan, write_homefs=DEFAULT, create_disk=DEFAULT) as calls:
            with self.assertRaisesRegex(ValueError, "513 steps exceed the guest plan limit"):
                guest_plan.stage_installed_tree(self.root, self.root, self.root / "build.img", steps, ())
        calls["write_homefs"].assert_not_called()
        calls["create_disk"].assert_not_called()

    def test_source_lists_preserve_member_order_and_split_at_the_limit(self):
        extra = ["bin/link.o", "bin/logo.o", "bin/title.o", "kernel/core/helpers.o"]
        self.objects[6:6] = extra
        assets = {
            "bin/readme.o": ("bin/readme.txt", "wrap"),
            "bin/link.o": ("bin/link.txt", "wrap"),
            "bin/logo.o": ("bin/logo.bmp", "wrap"),
            "bin/title.o": ("bin/title.txt", "wrap-text"),
        }
        profiles = {
            "kernel/core/main.cc": "kernel",
            "kernel/core/helpers.cc": "kernel",
            "kernel/doom/play.cc": "doom",
        }
        with patch.multiple(guest_plan, OBJECT_LIST_LIMIT=2, SOURCE_PROFILES=profiles,
                            production_assets=lambda root: assets):
            steps, _, _ = guest_plan.source_plan(self.root, True)
        jobs = {name: contents for _, name, contents in steps}
        self.assertEqual(jobs[b"asset0.job"], guest_plan.job_contents(
            "wrap", "/plan/assets", "/bin/readme.txt", "/tmp/i001.o", "/bin/link.txt", "/tmp/i006.o",
        ))
        self.assertEqual(jobs[b"asset1.job"], guest_plan.job_contents(
            "wrap", "/plan/assets", "/bin/logo.bmp", "/tmp/i007.o",
        ))
        self.assertEqual(jobs[b"asset2.job"], guest_plan.job_contents(
            "wrap-text", "/plan/assets", "/bin/title.txt", "/tmp/i008.o",
        ))
        self.assertEqual(jobs[b"source0.job"], guest_plan.job_contents(
            "define kernel", "sources",
            "/kernel/core/main.cc", "/tmp/i004.o", "/kernel/core/helpers.cc", "/tmp/i009.o",
        ))

    def test_guest_manifest_keeps_step_order_and_reads_requests_from_the_source_mount(self):
        steps, _, _ = guest_plan.source_plan(self.root, True)
        files = guest_plan.media_plan_files(steps)
        manifest = files[Path("cupidbuild.job")].splitlines()
        request_root = b"/plan/jobs/00/"
        self.assertEqual(manifest[:2], [b"assemble", request_root + b"a0.job"])
        install = manifest.index(b"install")
        self.assertEqual(manifest[install:install + 4], [
            b"install", request_root + b"i0.job", b"compile", request_root + b"install0.job",
        ])
        self.assertEqual(manifest[-2:], [b"kernel", request_root + b"kernel.job"])
        self.assertEqual(files[Path("jobs/00/i0.job")], b"/home/bin_programs_gen.cc\nbin\n")
        self.assertIn(b"include /src/kernel/fs\n", files[Path("jobs/00/install0.job")])

    def test_media_groups_jobs_without_changing_step_order(self):
        steps = tuple(("compile", f"a{index}.job".encode("ascii"), bytes([index])) for index in range(65))
        files = guest_plan.media_plan_files(steps)
        manifest = files[Path("cupidbuild.job")].splitlines()
        self.assertEqual(manifest[127], b"/plan/jobs/00/a63.job")
        self.assertEqual(manifest[129], b"/plan/jobs/01/a64.job")
        self.assertEqual(files[Path("jobs/01/a64.job")], b"\x40")

    def test_media_rejects_duplicate_or_outside_job_paths(self):
        for names in ((b"same", b"same"), (b"../outside",)):
            with self.subTest(names=names), self.assertRaises(ValueError):
                guest_plan.media_plan_files(tuple(("compile", name, b"") for name in names))

    def test_plan_iso_stages_only_generated_job_files(self):
        with tempfile.TemporaryDirectory() as temp:
            scratch = Path(temp)

            def publish(publisher, root, engine, output, members, *, source_directory, source_overrides):
                self.assertEqual(root, self.root)
                self.assertEqual(members, ("jobs", "jobs/00", "cupidbuild.job", "jobs/00/one.job"))
                self.assertEqual(source_overrides, {})
                self.assertEqual((source_directory / "cupidbuild.job").read_bytes(),
                                 b"compile\n/plan/jobs/00/one.job\n")
                self.assertEqual((source_directory / "jobs/00/one.job").read_bytes(), b"request\n")
                return 0

            with patch.object(guest_plan, "publish_source_iso", side_effect=publish):
                self.assertEqual(guest_plan.publish_plan_iso(
                    scratch / "publisher", self.root, scratch / "p.iso",
                    (("compile", b"one.job", b"request\n"),)), 0)

    def test_production_plan_carries_assets_under_the_plan_mount(self):
        scratch = Path("scratch")
        with patch.object(guest_plan, "replay") as replay:
            guest_plan.check(scratch, self.root, "qemu", 10, True)
        _, _, _, _, steps, mounts, inputs, _ = replay.call_args.args
        self.assertEqual(mounts, (("s.iso", "/src"), ("d.iso", "/src/kernel/doom")))
        self.assertEqual(len(inputs), 2)
        assets = replay.call_args.kwargs["asset_input"]
        self.assertEqual(assets, (self.root, ("bin", "bin/readme.txt")))
        with tempfile.TemporaryDirectory() as temporary:
            with patch.object(guest_plan, "publish_source_iso", return_value=0) as publish:
                guest_plan.publish_plan_iso(Path("publisher"), self.root,
                                            Path(temporary) / "p.iso", steps, assets)
            self.assertEqual(publish.call_args.args[-1][-3:], (
                "assets", "assets/bin", "assets/bin/readme.txt",
            ))
            self.assertEqual(publish.call_args.kwargs["source_overrides"], {
                "assets": self.root,
                "assets/bin": self.root / "bin",
                "assets/bin/readme.txt": self.root / "bin/readme.txt",
            })

    def test_duplicate_link_input_fails_before_creating_media(self):
        self.objects.insert(0, self.objects[0])
        with self.assertRaisesRegex(ValueError, "repeats a pass-one object"):
            guest_plan.source_plan(self.root, False)

    def test_unknown_asset_output_fails_before_creating_media(self):
        self.objects.remove("bin/readme.o")
        with self.assertRaisesRegex(ValueError, "unexpected source-plan object bin/readme[.]o"):
            guest_plan.source_plan(self.root, False)

    def test_link_only_stages_checked_objects_and_one_kernel_request(self):
        scratch = Path("scratch")
        with patch.object(Path, "is_file", return_value=True), \
                patch.multiple(guest_plan, verify_pass_one=DEFAULT, replay=DEFAULT) as calls:
            guest_plan.check_kernel_job(scratch, self.root, "qemu", 10)
        calls["verify_pass_one"].assert_called_once_with(scratch, self.root, self.objects[:-1])
        _, _, _, _, steps, mounts, inputs, references, staged = calls["replay"].call_args.args
        self.assertEqual(mounts, (("s.iso", "/src"),))
        self.assertEqual(inputs, ((self.root, guest_plan.iso_members(guest_plan.KERNEL_BUILD_FILES)),))
        self.assertEqual(references, {})
        self.assertEqual(staged, tuple(
            f"{self.root / obj}:/obj0/i{index:03}.o" for index, obj in enumerate(self.objects[:-1])
        ))
        self.assertEqual(steps, (("kernel", b"kernel.job", guest_plan.job_contents(
            *(f"/disk/obj0/i{index:03}.o" for index in range(len(self.objects) - 1))
        )),))

    def test_link_only_rejects_missing_checked_objects_before_staging(self):
        with patch.object(Path, "is_file", lambda path: path.name != "play.o"), \
                patch.object(guest_plan, "replay") as replay:
            with self.assertRaisesRegex(ValueError, "checked pass-one objects are missing: kernel/doom/play.o"):
                guest_plan.check_kernel_job(Path("scratch"), self.root, "qemu", 10)
        replay.assert_not_called()

    def test_link_only_rejects_stale_objects_before_staging(self):
        def read_binary(path):
            return b"stale" if path.name == "checked-pass-one.elf" else b"expected"

        with patch.object(Path, "is_file", return_value=True), \
                patch.object(Path, "read_bytes", read_binary), \
                patch.object(guest_plan, "run_host_tool") as link, \
                patch.object(guest_plan, "replay") as replay:
            with self.assertRaisesRegex(ValueError, "staged objects differ from the checked pass-one link"):
                guest_plan.check_kernel_job(Path("scratch"), self.root, "qemu", 10)
        expected_objects = [self.root / name for name in self.objects[:-1]]
        self.assertEqual(link.call_args.args[0], "cupidld")
        self.assertEqual(link.call_args.args[-len(expected_objects):], tuple(expected_objects))
        replay.assert_not_called()


class GuestMountRetryTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.scratch = Path(scratch.name)
        self.mounts = (("s.iso", "/src"), ("a.iso", "/assets"))
        self.markers = [f"VFS: mounted 'iso9660' at '{mount}'" for _, mount in self.mounts]
        self.failure = subprocess.CalledProcessError(1, "gui_terminal_smoke.py")
        self.runners = self.enterContext(patch.multiple(
            kernel_plan, BUILD=self.scratch, run=DEFAULT,
            write_reference_disk=DEFAULT, read_homefs=DEFAULT,
            compare_homefs_files=DEFAULT, boot_disk=DEFAULT,
        ))
        self.runners["compare_homefs_files"].return_value = {"disk-prefix.img": b"checked prefix"}

    def execute(self, transcript):
        log = self.scratch / "kernel-source-plan-runtime.log"
        log.write_text(transcript, encoding="utf-8")
        kernel_plan.execute_kernel_plan(
            self.scratch, self.scratch, self.scratch / "build.img", "qemu", 10, {}, self.mounts,
        )

    def test_retry_once_when_a_mount_command_misses_its_marker(self):
        run = self.runners["run"]
        run.side_effect = [self.failure, None]
        self.execute(f"{self.markers[0]}\n[terminal] command complete\n")
        self.assertEqual(run.call_count, 2)
        self.assertEqual(*run.call_args_list)
        self.runners["boot_disk"].assert_called_once()

    def test_worker_failure_after_mounts_is_reported_without_retry(self):
        run = self.runners["run"]
        run.side_effect = self.failure
        transcript = "\n".join((*self.markers, "[terminal] command complete",
                                "[cupidbuild-guest] stopped at /home/compile.job"))
        with self.assertRaises(subprocess.CalledProcessError):
            self.execute(transcript)
        run.assert_called_once()
        self.runners["boot_disk"].assert_not_called()

    def test_installed_tree_enters_project_before_running_worker(self):
        self.runners["compare_homefs_files"].return_value = {"project/build/disk-prefix.img": b"nested prefix"}
        kernel_plan.execute_kernel_plan(
            self.scratch, self.scratch, self.scratch / "build.img", "qemu", 10, {},
            project_directory="/home/project", output_directory="/home/project/build",
        )
        arguments = self.runners["run"].call_args.args
        setup = [arguments[index + 1] for index, token in enumerate(arguments) if token == "--setup-command"]
        self.assertEqual(setup, ["cd /home/project"])
        self.assertEqual(arguments[arguments.index("--command") + 1], "exec /disk/b")
        comparison = self.runners["compare_homefs_files"].call_args.args[1]
        self.assertEqual(len(comparison), 7)
        self.assertTrue(all(name.startswith("project/build/") for name in comparison))
        self.assertEqual(self.runners["boot_disk"].call_args.args[1], b"nested prefix")

    def test_complete_image_boots_guest_file_without_extension(self):
        product = "project/build/cupidos.img"
        self.runners["compare_homefs_files"].return_value = {product: b"complete disk"}
        kernel_plan.execute_kernel_plan(
            self.scratch, self.scratch, self.scratch / "build.img", "qemu", 10, {},
            project_directory="/home/project", output_directory="/home/project/build", image_mib=32,
        )
        self.assertIn(product, self.runners["compare_homefs_files"].call_args.args[1])
        reference = self.runners["write_reference_disk"].call_args
        self.assertEqual(reference.args[-1], 32)
        boot = self.runners["boot_disk"].call_args
        self.assertEqual(boot.args[1], b"complete disk")
        self.assertTrue(boot.kwargs["complete"])
        with patch.object(disk_runtime, "run") as launch:
            disk_runtime.boot_disk(*boot.args, **boot.kwargs)
        launch.assert_called_once()
        self.assertEqual(boot.args[0].read_bytes(), b"complete disk")
