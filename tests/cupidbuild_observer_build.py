"""Build observer-based test programs with the installed Cupid tools."""

import os
import shutil
from pathlib import Path

from tools import artifact_size_contract as contract
from tools import bootstrap_toolchain as seed


ROOT = Path(__file__).resolve().parents[1]


def build_checked_observer(source, program, extra_sources, extra_roles=()):
    """Build a private caller using the published host runtime and observer plan."""
    windows = os.name == "nt"
    seeds = ROOT / "bootstrap/seeds"
    host = "i386-windows" if windows else "i386-linux"
    checked = seed.freeze_seed_inputs(seeds / host / "manifest.json", source.parent / "seed")
    plan_seed = seed.verify_seed_inputs(seeds / "i386-linux/manifest.json") if windows else checked
    plan = plan_seed.manifest["build_plan"]
    windows_profile = {"utf8": True, "user_link_aliases": True, "observer_workers": True}
    if windows:
        seed._require_seed_pair_identity(checked, plan_seed)
        plan = seed._windows_build_plan(plan, **windows_profile)

    roles = {"runtime", "publication_runtime", "cupidbuild_host", "path_encoding",
             "windows_utf8_build", *extra_roles}
    rows = [*extra_sources, *(row for row in plan["sources"] if row["name"] in roles)]
    assembly = plan.get("assembly_sources", [
        {"name": "start", "path": "/toolchain/hosted/i386-linux/start.asm"},
    ])
    paths = set(ROOT / row["path"].lstrip("/") for row in (*rows, *assembly))
    paths.add(ROOT / "toolchain/hosted/i386-linux/runtime.cc")
    paths.update((ROOT / "toolchain").glob("*.h"))
    paths.update(ROOT / fragment for fragment in seed.CUPIDBUILD_HOST_FRAGMENTS)
    paths.update((ROOT / "toolchain/hosted/i386-linux/include").glob("*.h"))
    for path in sorted(paths):
        destination = source / path.relative_to(ROOT)
        if not destination.exists():
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(path, destination)

    runner = seed.ToolRunner(source)
    objects = {}
    for row in rows:
        obj = source / (row["name"] + ".o")
        contract._compile_source(checked, runner, source, row["path"].lstrip("/"), obj,
                                 row.get("definitions", []), row["gnu_extensions"], 600)
        objects[row["name"]] = obj
    for row in assembly:
        obj = source / (row["name"] + ".o")
        contract._run_checked_tool(checked, runner, "cupidasm",
                                  ["-f", "elf32", source / row["path"].lstrip("/"), "-o", obj],
                                  row["name"], 180)
        objects[row["name"]] = obj
    order = ["start", *[row["name"] for row in rows],
             *[row["name"] for row in assembly if row["name"] != "start"]]
    if windows:
        arguments = seed._windows_link_arguments("cupidbuild", program, objects, order,
                                                 **windows_profile)
        contract._run_checked_tool(checked, runner, "cupidld", arguments, "observer caller", 180)
        seed._validate_static_i386_pe32(program, seed.EXPECTED_WINDOWS_TARGET["entry"],
                                       seed._windows_profile_imports("cupidbuild", **windows_profile))
    else:
        contract._link_contract(checked, runner, [objects[name] for name in order],
                                program, False, 180)
        program.chmod(0o700)
    seed.require_live_seed_inputs(checked, plan_seed)
    return checked, plan_seed
