"""Run the real root Make graph with small, synchronized frontier recipes."""

from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
GENERATED = ("bin_programs_gen", "docs_programs_gen", "demos_programs_gen")
PROBE = '''
from pathlib import Path
import sys
import time

root, role = Path(sys.argv[1]), sys.argv[2]
if role in ("left", "right"):
    (root / role).touch()
    peer = "right" if role == "left" else "left"
    deadline = time.monotonic() + 5
    while not (root / peer).exists():
        if time.monotonic() > deadline:
            raise SystemExit("generated prerequisites lost parallel execution")
        time.sleep(0.01)
elif role == "generated":
    time.sleep(0.2)
    (root / "generated-done").touch()
elif role == "user":
    if not (root / "generated-done").exists():
        raise SystemExit("user frontier overlapped generated frontier")
    (root / "user-done").touch()
elif role == "suite":
    if not (root / "user-done").exists():
        raise SystemExit("test suite started before its frontiers completed")
else:
    raise SystemExit("unknown probe role")
'''


TOOLCHAIN_PROBE = """
from pathlib import Path
import sys
import time

group, fail = sys.argv[1:]
if group == "check-test-sdk":
    time.sleep(0.15)
    Path("checked").touch(exist_ok=False)
elif group == "test":
    assert len(list(Path(".").glob("ran-test-*"))) == 8
    Path("complete").touch()
else:
    if not Path("checked").exists():
        raise SystemExit("group ran before SDK verification")
    Path("ran-" + group).touch(exist_ok=False)
    deadline = time.monotonic() + 5
    while len(list(Path(".").glob("ran-test-*"))) < 2:
        if time.monotonic() > deadline:
            raise SystemExit("contract groups ran serially")
        time.sleep(0.01)
if group == fail:
    raise SystemExit("intentional failure in " + group)
"""


class MakeFrontierOrderTests(unittest.TestCase):
    def test_toolchain_groups_wait_for_sdk_and_propagate_failure(self):
        make = shutil.which("make")
        if make is None:
            self.skipTest("GNU Make is unavailable")
        # Keep the real prerequisites and job scheduling. Replace each
        # recipe with one marker instead of launching the full SDK.
        source = (ROOT / "toolchain/Makefile").read_text(encoding="utf-8")
        graph = source[source.index("override CONTRACT_TESTS :="):source.index("# Generated C sources remain")]
        rules = []
        for line in graph.replace("\\\n", " ").splitlines():
            if not line.startswith("\t"):
                rules.append(line)
            elif not rules[-1].startswith("\t"):
                rules.append(f'\t"{Path(sys.executable).as_posix()}" probe.py $@ $(FAIL)')
        for fail in ("none", "check-test-sdk", "test-machine"):
            with self.subTest(fail=fail), tempfile.TemporaryDirectory() as temp:
                root = Path(temp)
                (root / "probe.py").write_text(TOOLCHAIN_PROBE, encoding="utf-8")
                (root / "Makefile").write_text("\n".join(rules) + "\n", encoding="utf-8")
                result = subprocess.run([make, "-j4", "test", "FAIL=" + fail],
                                        cwd=root, capture_output=True, text=True, timeout=30)
                log = result.stdout + result.stderr
                self.assertEqual(result.returncode == 0, fail == "none", log)
                self.assertEqual((root / "complete").exists(), fail == "none", log)
                if fail == "check-test-sdk":
                    self.assertFalse(list(root.glob("ran-test-*")), log)
                if fail != "none":
                    self.assertIn("intentional failure in " + fail, log)

    def test_parallel_test_serializes_frontiers_and_keeps_nested_jobs_parallel(self):
        make = shutil.which("make")
        if make is None:
            self.skipTest("GNU Make is unavailable")
        with tempfile.TemporaryDirectory(prefix="cupid-make-frontiers-") as temporary:
            directory = Path(temporary)
            script = directory / "probe.py"
            script.write_text(PROBE, encoding="utf-8")
            command = (f'"{Path(sys.executable).as_posix()}" '
                       f'"{script.as_posix()}" "{directory.as_posix()}"')
            overlay = directory / "frontiers.mk"
            overlay.write_text(
                ".PHONY: fixture-left fixture-right\n"
                "fixture-left:\n\t" + command + " left\n"
                "fixture-right:\n\t" + command + " right\n"
                "test-generated-cupidc-frontier: fixture-left fixture-right\n\t" +
                command + " generated\n"
                "test-user-cupidc-frontier:\n\t" + command + " user\n"
                "test:\n\t" + command + " suite\n", encoding="utf-8")
            arguments = [make, "--no-print-directory", "-j4", "-f", str(ROOT / "Makefile"),
                         "-f", str(overlay), "CUPIDC_PRODUCTION_FRONTIER_INPUTS="]
            for name in GENERATED:
                for suffix in ("cc", "o"):
                    arguments.extend(("-o", f"kernel/util/{name}.{suffix}"))
            result = subprocess.run([*arguments, "test"], cwd=ROOT,
                                    capture_output=True, text=True, timeout=30)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            for name in ("left", "right", "generated-done", "user-done"):
                self.assertTrue((directory / name).is_file(), name)


if __name__ == "__main__":
    unittest.main()
