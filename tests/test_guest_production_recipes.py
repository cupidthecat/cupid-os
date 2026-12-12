## @file
#  @brief Inspect complete guest input recipes after the production build is warm.

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch


GUEST = Path(__file__).resolve().parents[1] / "bootstrap" / "guest"
with patch.object(sys, "path", [str(GUEST), *sys.path]):
    import check_guest_install_runtime as installer
    from check_guest_asset_bundle import production_assets
    from check_guest_install_runtime import INSTALL_SOURCES, installation_jobs


class GuestProductionRecipesTests(unittest.TestCase):
    def test_installation_compile_jobs_keep_guest_path_separators(self):
        with tempfile.TemporaryDirectory(prefix="cupid-install-paths-") as directory:
            root = Path(directory)
            for header in installer.INSTALL_HEADERS:
                path = root / header
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"header")
            filesystems = []

            def write_homefs(path, files):
                filesystems.append(dict(files))

            def create_disk(path, *arguments, **options):
                path.write_bytes(b"disk")

            def compare(payload, references):
                return {name: b"checked" for name in references}

            jobs = {source: f"/home/{source}\nbin\n".encode("ascii") for source in INSTALL_SOURCES}
            with (patch.object(installer, "installation_jobs", return_value=jobs),
                  patch.object(installer, "write_homefs", side_effect=write_homefs),
                  patch.object(installer, "create_disk", side_effect=create_disk),
                  patch.object(installer, "run"), patch.object(installer, "read_homefs"),
                  patch.object(installer, "compare_homefs_files", side_effect=compare)):
                objects = installer.rebuild_installation_objects(root / "work", root, "qemu", 10)

            expected = {source.removesuffix(".cc") + ".o" for source in INSTALL_SOURCES}
            self.assertEqual(set(objects), expected)
            self.assertEqual({files[b"cupidc.job"].splitlines()[1] for files in filesystems[:3]},
                             {f"/home/{obj}".encode("ascii") for obj in expected})

    def test_warm_build_exposes_assets_and_installation_for_both_seed_hosts(self):
        with tempfile.TemporaryDirectory(prefix="cupid-warm-recipes-") as directory:
            root = Path(directory)
            seed = "bootstrap/seeds"
            makefile = (
                "ifeq ($(OS),Windows_NT)\n"
                f"SEED := {seed}/i386-windows/cupidobj.exe\n"
                "else\n"
                f"SEED := {seed}/i386-linux/cupidobj.elf\n"
                "endif\n"
                "kernel/kernel.elf: src/apps/bin/readme.o image.jpg.o\n"
                "src/apps/bin/readme.o: Makefile $(SEED)\n"
                "\tcupidbuild run --tool cupidobj -- wrap-text src/apps/bin/readme.cc --identity bin/readme.cc -o $@\n"
                "image.jpg.o: Makefile $(SEED)\n"
                "\tcupidbuild embed-jpeg --seed-manifest manifest.json --root . "
                "--seed-release release.json --source image.jpg --output $@\n"
            )
            for kind, source in zip(("bin", "docs", "demos"), INSTALL_SOURCES):
                destination = '"$(CURDIR)/$@"' if kind == "bin" else "$@"
                makefile += (
                    f"{source}: Makefile $(SEED)\n"
                    f"\tcupidbuild run --tool cupidobj -- install-source {kind} "
                    f"--{kind} {kind}/readme.cc -o {destination}\n"
                )
            inputs = (
                Path("Makefile"),
                Path(f"{seed}/i386-windows/cupidobj.exe"),
                Path(f"{seed}/i386-linux/cupidobj.elf"),
            )
            outputs = (Path("kernel/kernel.elf"), Path("src/apps/bin/readme.o"),
                       Path("image.jpg.o"), *(Path(source) for source in INSTALL_SOURCES))
            for path in (*inputs, *outputs):
                target = root / path
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(makefile.encode("ascii") if path.name == "Makefile" else b"checked")
                timestamp = 1_600_000_000 if path in inputs else 1_600_000_001
                os.utime(target, (timestamp, timestamp))
            before = {path: ((root / path).read_bytes(), (root / path).stat().st_mtime_ns)
                      for path in outputs}

            for host in ("Windows_NT", "Linux"):
                with self.subTest(host=host), patch.dict(os.environ, {"OS": host}):
                    warm = subprocess.run(
                        ["make", "--no-print-directory", "-n", "kernel/kernel.elf", *INSTALL_SOURCES],
                        cwd=root, check=True, capture_output=True, text=True, timeout=30,
                    )
                    self.assertNotIn("--tool cupidobj --", warm.stdout)
                    self.assertNotIn("embed-jpeg", warm.stdout)
                    self.assertEqual(production_assets(root), {
                        "src/apps/bin/readme.o": ("src/apps/bin/readme.cc", "wrap-text"),
                        "image.jpg.o": ("image.jpg", "wrap-jpeg"),
                    })
                    self.assertEqual(installation_jobs(root), {
                        source: f"/home/{source}\n{kind}\n--{kind}\n/{kind}/readme.cc\n".encode("ascii")
                        for kind, source in zip(("bin", "docs", "demos"), INSTALL_SOURCES)
                    })
            self.assertEqual(before, {
                path: ((root / path).read_bytes(), (root / path).stat().st_mtime_ns)
                for path in outputs
            })
            wrong = makefile.replace("--identity bin/readme.cc", "--identity src/apps/bin/readme.cc")
            (root / "Makefile").write_text(wrong, encoding="ascii")
            with self.assertRaisesRegex(ValueError, "unexpected asset recipe"):
                production_assets(root)
