#!/usr/bin/env python3
## @file
#  @brief Rebuild the guest toolchain from the installed editable checkout.
"""Check the installed toolchain plan and execute its rebuilt tools."""

import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from check_guest_runtime import (
    BUILD_FAILURE_PATTERN,
    COMPILER_REAPED,
    ROOT,
    compare_homefs_files,
    create_disk,
    read_homefs,
    run,
    write_homefs,
)
from check_guest_user_runtime import USER_OUTPUT, USER_PROJECT_FILES, USER_SOURCES
from tools.build_graph_preprocessor import include_directives
from guest_toolchain_sources import PEERS, PROJECT_DIRECTORY, hosted_disassembly, job_contents, peer_fixture
from source_iso import ordered_sources
from tools.checkout_paths import guest_project_root


PROJECT_SOURCE_ROOT = "/home/project"
PROJECT_OUTPUT = PROJECT_DIRECTORY / "build"
TOOL_PLANS = {
    "cupidc": "compiler.job",
    "cupidasm": "assembler.job",
    "cupiddis": "disassembler.job",
    "cupidld": "linker.job",
    "cupidobj": "object.job",
    "cupidbuild": "builder.job",
}
BEHAVIOR_FILES = (Path("src/kernel/cpu/isr.asm"), Path("file_example_JPG_1MB.jpg"))
INCLUDE_ROOTS = (
    ("toolchain", ("quoted", "angle")),
    ("toolchain/hosted/i386-linux/include", ("angle",)),
    ("user", ("quoted",)),
)


def tool_sources() -> dict[str, tuple[str, ...]]:
    return {name: PEERS[name] for name in TOOL_PLANS}


def project_plan_files() -> dict[Path, bytes]:
    sources = tool_sources()
    union = sources["cupidbuild"]
    if len(set(union)) != len(union) or any(not set(group).issubset(union) for group in sources.values()):
        raise ValueError("guest tool source mappings disagree")
    objects = {source: f"build/i{index:03}.o" for index, source in enumerate(union)}

    files = {
        PROJECT_DIRECTORY / "cupidbuild.job": job_contents(
            "mkdir", "build", "compile-list", "sources.job",
            *(value for filename in TOOL_PLANS.values() for value in ("link", filename)),
        ),
        PROJECT_DIRECTORY / "sources.job": job_contents(
            f"root {PROJECT_SOURCE_ROOT}", "sources",
            *(path for source in union for path in (f"/{source}", objects[source])),
        ),
        PROJECT_DIRECTORY / "check-compiler.job": job_contents(
            f"{PROJECT_SOURCE_ROOT}/toolchain/ctool.cc",
            f"{PROJECT_SOURCE_ROOT}/{PROJECT_OUTPUT.as_posix()}/ctool-check.o",
        ),
    }
    for name, filename in TOOL_PLANS.items():
        files[PROJECT_DIRECTORY / filename] = job_contents(
            f"build/{name}.elf", "0x01e00000", f"{name}_guest_run",
            *(objects[source] for source in sources[name]),
        )
    output = f"{PROJECT_SOURCE_ROOT}/{PROJECT_OUTPUT.as_posix()}"
    for peer, result in (("cupidasm", "asm-check.o"), ("cupidld", "hello-check.elf"),
                         ("cupidobj", "jpeg-check.o")):
        jobs, _, (previous, _) = peer_fixture(ROOT, ROOT / "build/guest-engine", peer)
        contents = jobs[0][1].replace(f"/home/{previous}".encode("ascii"), f"{output}/{result}".encode("ascii"))
        for source, replacement in (
            ("/disk/in.asm", f"{PROJECT_SOURCE_ROOT}/src/kernel/cpu/isr.asm"),
            ("/disk/in.o", f"{PROJECT_SOURCE_ROOT}/user/build/hello.o"),
            ("/disk/in.jpg", f"{PROJECT_SOURCE_ROOT}/file_example_JPG_1MB.jpg"),
        ):
            contents = contents.replace(source.encode("ascii"), replacement.encode("ascii"))
        files[PROJECT_DIRECTORY / f"check-{peer}.job"] = contents
    files[PROJECT_DIRECTORY / "bad-code.asm"] = job_contents(
        "; @file bad-code.asm",
        "; @brief Feed CupidDis an incomplete two-byte opcode.",
        ";",
        "; The 32-bit text section ends after the 0x0f prefix. This fixture is for",
        "; disassembly only and has no entry point.",
        "",
        "[BITS 32]",
        "section .text",
        "db 0x0f",
    )
    files[PROJECT_DIRECTORY / "check-bad-asm.job"] = job_contents(
        f"{PROJECT_SOURCE_ROOT}/{PROJECT_DIRECTORY.as_posix()}/bad-code.asm", f"{output}/asm-check.o",
    )
    files[PROJECT_DIRECTORY / "check-cupiddis.job"] = job_contents(f"{output}/asm-check.o", f"{output}/asm-check.txt")
    files[PROJECT_DIRECTORY / "check-bad-dis.job"] = job_contents(
        f"{PROJECT_SOURCE_ROOT}/{PROJECT_DIRECTORY.as_posix()}/bad-code.asm", f"{output}/asm-check.txt",
    )
    return files


def toolchain_project_files(root: Path) -> frozenset[Path]:
    """Return reviewed plans, their include closure and peer behavior fixtures."""
    plans = project_plan_files()
    for path, expected in plans.items():
        if (root / path).read_bytes() != expected:
            raise ValueError(f"{path.as_posix()} differs from the guest tool source mapping")

    pending = list(map(Path, tool_sources()["cupidbuild"]))
    sources = set()
    while pending:
        relative = pending.pop()
        if relative in sources:
            continue
        source = root / relative
        text = source.read_text(encoding="utf-8")
        sources.add(relative)
        for directive in include_directives(text, relative.as_posix()):
            if directive.spelling is None:
                raise ValueError(f"{relative.as_posix()} has an unresolved include at line {directive.line}")
            directories = ([source.parent] if directive.kind == "quoted" else [])
            directories += [root / name for name, forms in INCLUDE_ROOTS if directive.kind in forms]
            candidates = [directory / directive.spelling for directory in directories]
            target = next((path.resolve() for path in candidates if path.is_file()), None)
            if target is None or not target.is_relative_to(root.resolve()):
                raise ValueError(f"{relative.as_posix()} cannot resolve include {directive.spelling!r}")
            pending.append(target.relative_to(root.resolve()))
    for path in BEHAVIOR_FILES:
        if not (root / path).is_file():
            raise ValueError(f"missing guest tool behavior input {path.as_posix()}")
    return frozenset(sources | set(plans) | set(BEHAVIOR_FILES))


def product_references(root: Path, directory: str) -> dict[str, Path]:
    build = root / "build/guest-engine"
    references = {
        f"{directory}/i{index:03}.o": build / Path(source).with_suffix(".o").name
        for index, source in enumerate(tool_sources()["cupidbuild"])
    }
    references.update((f"{directory}/{name}.elf", build / f"{name}-guest.elf")
                      for name in tool_sources())
    return references


def check_native(scratch: Path, root: Path) -> None:
    """Execute the same plan with the Linux worker's fixed project cwd."""
    project = scratch / "home/project"
    files = toolchain_project_files(root)
    for source in files:
        destination = project / source
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(root / source, destination)
    for source in project_plan_files():
        shutil.copyfile(root / source, project / source.name)

    runner = root / "build/guest-engine/cupidbuild-guest-linux-contract.elf"
    result = subprocess.run([runner, scratch], capture_output=True, check=True, timeout=1200)
    if b"[cupidbuild-guest] build complete" not in result.stdout:
        raise ValueError(result.stdout.decode("utf-8", errors="replace"))
    for path, reference in product_references(root, "build").items():
        if (project / path).read_bytes() != reference.read_bytes():
            raise ValueError(f"native guest tool product differs from {reference}")
    print(f"The installed source closure rebuilt all {len(tool_sources()['cupidbuild'])} objects "
          f"and all {len(tool_sources())} tool images through the Linux worker.")


def check_native_rejections(scratch: Path, root: Path) -> None:
    project = scratch / "home/project"
    project.mkdir(parents=True)
    for path, contents in project_plan_files().items():
        (project / path.name).write_bytes(contents)
    build = project / "build"
    build.mkdir()
    outputs = tuple(build / f"{name}.elf" for name in tool_sources())
    sentinel = b"preceding tool image"
    for path in outputs:
        path.write_bytes(sentinel)
    job = project / "sources.job"
    original = job.read_bytes()
    for invalid in (
        original.replace(b"root /home/project\n", b"root /home/project/../project\n"),
        original.replace(b"build/i001.o", b"/home/project/build/i000.o"),
    ):
        job.write_bytes(invalid)
        result = subprocess.run([root / "build/guest-engine/cupidbuild-guest-linux-contract.elf", scratch],
                                capture_output=True, check=True, timeout=120)
        if b"[cupidc-guest] invalid compile list" not in result.stdout:
            raise ValueError(result.stdout.decode("utf-8", errors="replace"))
        if any(path.read_bytes() != sentinel for path in outputs) or (build / "i000.o").exists():
            raise ValueError("a rejected self-host plan changed a prior output")
    print(f"The Linux worker preserved all {len(outputs)} tool images across two malformed self-host requests.")


def write_file_probe(path: Path, operations: list[tuple[str, int, str]]) -> None:
    lines = ["void main() {"]
    for call, expected, label in operations:
        lines.extend((f"    if ({call} != {expected}) {{",
                      f'        serial_printf("[toolchain-check] failed {label}\\n");',
                      "        return;", "    }"))
    lines.extend((f'    serial_printf("[toolchain-check] ready {path.stem}\\n");', "}"))
    path.write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")


def check(scratch: Path, root: Path, qemu: str, timeout: float, first_generation: Path | None = None,
          *, user_build: Path | None = None, save_first_generation: Path | None = None) -> None:
    if first_generation is not None and save_first_generation is not None:
        raise ValueError("cannot save a new first generation while resuming one")
    if save_first_generation is not None and not save_first_generation.parent.is_dir():
        raise ValueError(f"snapshot directory does not exist: {save_first_generation.parent}")
    build = root / "build/guest-engine"
    staged_worker = () if first_generation else (f"{(build / 'cupidbuild-guest.elf').resolve(strict=True)}:/b",)
    user_build = user_build or root / "user/build"
    user_references = {}
    if save_first_generation is None:
        for source in USER_SOURCES:
            name = Path(source).stem
            user_references[f"project/user/build/{name}.o"] = (user_build / f"{name}.o").resolve(strict=True)
            user_references[f"project/user/build/{name}.elf"] = (user_build / name).resolve(strict=True)
    files = toolchain_project_files(root) | set(map(Path, USER_PROJECT_FILES))
    homefs = scratch / "homefs.sys"
    inputs = {f"project/{source.as_posix()}": root / source for source in ordered_sources(files)}
    home_output = f"project/{PROJECT_OUTPUT.as_posix()}"
    if first_generation:
        shutil.copyfile(first_generation, homefs)
        compare_homefs_files(homefs.read_bytes(), inputs | product_references(root, home_output))
    else:
        write_homefs(homefs, tuple((name.encode("ascii"), path.read_bytes()) for name, path in inputs.items()))
    image = scratch / "toolchain.img"
    directory = f"{PROJECT_SOURCE_ROOT}/{PROJECT_DIRECTORY.as_posix()}"
    output = f"{directory}/build"
    completed = r"\[terminal\] command complete"
    built = r"\[cupidbuild-guest\] build complete" + COMPILER_REAPED
    log = "toolchain-project-first-generation.log" if save_first_generation else "toolchain-project-runtime.log"
    smoke = ("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "4", "--cpu", "max",
             "--nic", "e1000", "--timeout", str(timeout), "--key-pause", "1.2",
             "--image", str(image), "--log", str(build / log),
             "--require-command-completion", "--failure-pattern",
             BUILD_FAILURE_PATTERN + r"|\[toolchain-check\] failed|\[exec\] Cannot open|\[cupidc\] error")
    if save_first_generation is not None:
        create_disk(image, f"{homefs}:/homefs.sys", *staged_worker, production_root=root)
        run(*smoke, "--setup-command", f"cd {directory}", "--setup-success-pattern", completed,
            "--command", "exec /disk/b", "--success-pattern", built)
        payload = read_homefs(image)
        compare_homefs_files(payload, inputs | product_references(root, home_output))
        with tempfile.TemporaryDirectory(prefix=".cupid-first-generation-", dir=save_first_generation.parent) as temp:
            candidate = Path(temp) / "homefs.sys"
            candidate.write_bytes(payload)
            candidate.replace(save_first_generation)
        print(f"Saved the verified first guest generation to {save_first_generation}.")
        return

    moves = [(f'vfs_rename("{output}/{name}.elf", "{output}/previous-{name}.elf")', 0, name)
             for name in tool_sources()]
    valid_jobs = (("compiler", "cupidc"), ("cupidasm", "cupidasm"), ("cupiddis", "cupiddis"),
                  ("cupidld", "cupidld"), ("cupidobj", "cupidobj"))

    def copy_job(job: str, tool: str) -> tuple[str, int, str]:
        name = f"check-{job}.job"
        return (f'vfs_copy_file("{directory}/{name}", "/home/{tool}.job")',
                (root / PROJECT_DIRECTORY / name).stat().st_size, name)

    save = scratch / "save.cc"
    bad = scratch / "bad.cc"
    write_file_probe(save, moves + [copy_job(job, tool) for job, tool in valid_jobs])
    write_file_probe(bad, [copy_job("bad-asm", "cupidasm"), copy_job("bad-dis", "cupiddis")])
    create_disk(image, f"{homefs}:/homefs.sys", *staged_worker,
                f"{save}:/save.cc", f"{bad}:/bad.cc", production_root=root)

    commands = [
        (f"cd {directory}", completed),
        *([] if first_generation else [("exec /disk/b", built)]),
        ("cc /disk/save.cc", r"\[toolchain-check\] ready save"),
        ("exec build/previous-cupidbuild.elf",
         rf"\[elf\] Loaded {re.escape(output)}/previous-cupidbuild[.]elf as PID [1-9][0-9]*.*?"
         + "".join(rf"\[cupidld-guest\] wrote {re.escape(output)}/{name}[.]elf.*?" for name in tool_sources())
         + built),
        ("exec build/cupidc.elf", rf"\[cupidc-guest\] wrote {re.escape(output)}/ctool-check[.]o" + COMPILER_REAPED),
        (f"cd {PROJECT_SOURCE_ROOT}/user", completed),
        (f"exec {output}/cupidbuild.elf", built),
        (f"cd {directory}", completed),
        ("exec build/cupidasm.elf", rf"\[cupidasm-guest\] wrote {re.escape(output)}/asm-check[.]o" + COMPILER_REAPED),
        ("exec build/cupiddis.elf", rf"\[cupiddis-guest\] wrote {re.escape(output)}/asm-check[.]txt" + COMPILER_REAPED),
        ("cc /disk/bad.cc", r"\[toolchain-check\] ready bad"),
        ("exec build/cupidasm.elf", r"\[cupidasm-guest\] object code check failed.*?assembly failed: input" + COMPILER_REAPED),
        ("exec build/cupiddis.elf", r"\[cupiddis-guest\] inspection failed: input" + COMPILER_REAPED),
        ("exec build/cupidld.elf", rf"\[cupidld-guest\] wrote {re.escape(output)}/hello-check[.]elf" + COMPILER_REAPED),
        ("exec build/cupidobj.elf", rf"\[cupidobj-guest\] wrote {re.escape(output)}/jpeg-check[.]o" + COMPILER_REAPED),
    ]
    arguments = []
    for command, pattern in commands:
        arguments.extend(("--setup-command", command, "--setup-success-pattern", pattern))
    hello = f"{PROJECT_SOURCE_ROOT}/user/build/hello.elf"
    run(*smoke, *arguments, "--command", f"exec {hello}", "--success-pattern",
        rf"\[elf\] Loaded {re.escape(hello)} as PID (?P<pid>[1-9][0-9]*).*?"
        rf"\[elf-syscall\] pid=(?P=pid) op={USER_OUTPUT['hello']}[\r\n]+.*?"
        r"\[elf-syscall\] pid=(?P=pid) op=exit[\r\n]+.*?"
        r"\[PROCESS\] PID (?P=pid) released external image lease [0-9]+")

    references = product_references(root, home_output)
    references.update((f"{home_output}/previous-{name}.elf", build / f"{name}-guest.elf")
                      for name in tool_sources())
    references[f"{home_output}/ctool-check.o"] = build / "ctool.o"
    references[f"{home_output}/asm-check.o"] = root / "src/kernel/cpu/isr.o"
    disassembly = scratch / "isr-disassembly.txt"
    disassembly.write_bytes(hosted_disassembly(root, root / "src/kernel/cpu/isr.o", "--all"))
    references[f"{home_output}/asm-check.txt"] = disassembly
    references[f"{home_output}/hello-check.elf"] = user_references["project/user/build/hello.elf"]
    references[f"{home_output}/jpeg-check.o"] = root / "file_example_JPG_1MB.jpg.o"
    compare_homefs_files(read_homefs(image), references | user_references)
    print(f"Both guest tool generations, {len(tool_sources()['cupidbuild'])} objects, "
          "five peer behavior results and six user products matched.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--native", action="store_true", help="run the Linux worker contract")
    snapshot = parser.add_mutually_exclusive_group()
    snapshot.add_argument("--first-generation-snapshot", type=Path,
                          help="resume QEMU from a saved HomeFS after checking its sources and products")
    snapshot.add_argument("--save-first-generation-snapshot", type=Path,
                          help="run the first guest generation and save its verified HomeFS")
    parser.add_argument("--user-build", type=Path, help="directory of host user products from the compiler under test")
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=7200)
    args = parser.parse_args()
    if args.native and (args.first_generation_snapshot or args.save_first_generation_snapshot):
        parser.error("guest snapshots require QEMU")
    root = guest_project_root(args.production_root.resolve())
    with tempfile.TemporaryDirectory(prefix="cupid-toolchain-project-") as temporary:
        if args.native:
            scratch = Path(temporary)
            check_native(scratch, root)
            check_native_rejections(scratch / "rejected", root)
        else:
            check(Path(temporary), root, args.qemu, args.timeout, args.first_generation_snapshot,
                  user_build=args.user_build, save_first_generation=args.save_first_generation_snapshot)
