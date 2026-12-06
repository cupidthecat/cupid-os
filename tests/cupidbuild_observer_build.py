"""Build observer-based test programs with the installed Cupid tools."""

import os
import shutil
from pathlib import Path

from tools import artifact_size_contract as contract
from tools import bootstrap_toolchain as seed


ROOT = Path(__file__).resolve().parents[1]


def build_checked_observer(source, program, extra_sources=(), extra_roles=(), *, sdk_verifier=False):
    """Build a private caller or the full CupidBuild with the checked tools."""
    windows = os.name == "nt"
    seeds = ROOT / "bootstrap/seeds"
    host = "i386-windows" if windows else "i386-linux"
    checked = seed.freeze_seed_inputs(seeds / host / "manifest.json", source.parent / "seed")
    plan_seed = seed.verify_seed_inputs(seeds / "i386-linux/manifest.json") if windows else checked
    linux_plan = plan_seed.manifest["build_plan"]
    if sdk_verifier:
        linux_plan = seed._candidate_build_plan(linux_plan, include_sdk_verifier=True)
    plan = linux_plan
    windows_profile = {"utf8": True, "user_link_aliases": True, "observer_workers": True}
    if windows:
        seed._require_seed_pair_identity(checked, plan_seed)
        plan = seed._windows_build_plan(plan, **windows_profile)

    assembly = plan.get("assembly_sources", [
        {"name": "start", "path": linux_plan["startup"]},
    ])
    if sdk_verifier:
        order = [*plan["links"]["cupidbuild"], *(row["name"] for row in extra_sources)]
        rows = [*extra_sources, *(row for row in plan["sources"] if row["name"] in order)]
        assembly = [row for row in assembly if row["name"] in order]
    else:
        roles = {"runtime", "publication_runtime", "cupidbuild_host", "path_encoding",
                 "windows_utf8_build", *extra_roles}
        rows = [*extra_sources, *(row for row in plan["sources"] if row["name"] in roles)]
        order = ["start", *[row["name"] for row in rows],
                 *[row["name"] for row in assembly if row["name"] != "start"]]
    paths = set(ROOT / row["path"].lstrip("/") for row in (*rows, *assembly))
    if sdk_verifier:
        paths.update(seed._source_input_paths(
            ROOT, linux_plan, windows_utf8=windows, windows_user_link_aliases=windows,
            windows_observer_workers=windows,
        ).values())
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
        definitions = list(row.get("definitions", []))
        if not windows:
            definitions.extend(seed._sdk_verifier_definitions(row["name"], sdk_verifier))
        contract._compile_source(checked, runner, source, row["path"].lstrip("/"), obj,
                                 definitions, row["gnu_extensions"], 600)
        objects[row["name"]] = obj
    for row in assembly:
        obj = source / (row["name"] + ".o")
        contract._run_checked_tool(checked, runner, "cupidasm",
                                  ["-f", "elf32", source / row["path"].lstrip("/"), "-o", obj],
                                  row["name"], 180)
        objects[row["name"]] = obj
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
