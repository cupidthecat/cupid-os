#!/usr/bin/env python3
## @file
#  @brief Rebuild and boot the production kernel from source in one guest build.
"""Stage the production sources, run a guest build plan, and boot its disk."""

import argparse
from collections.abc import Callable, Collection, Iterable
from itertools import groupby, islice
from pathlib import Path, PurePosixPath
import re
import subprocess
import tempfile

from check_guest_assembly_runtime import ASSEMBLY_SOURCES
from check_guest_asset_bundle import production_assets
from check_guest_install_runtime import INSTALL_HEADERS, installation_jobs
from check_guest_kernel_link import production_objects
from check_guest_kernel_plan import execute_kernel_plan
from check_guest_profile_runtime import SOURCE_PROFILES, profile_options, project_input_paths
from check_guest_raw_assembly_runtime import RAW_PRODUCTS, TRAMPOLINE_OBJECT
from check_guest_runtime import BUILD, ROOT, build_plan_manifest, create_disk, read_disk_file, run_host_tool, write_homefs
from check_guest_toolchain_project import toolchain_project_files
from check_guest_user_runtime import USER_PROJECT_FILES
from source_iso import iso_members, ordered_sources, publish_source_iso
from guest_toolchain_sources import PROJECT_DIRECTORY, job_contents
from tools.checkout_paths import guest_project_root, in_checkout, iso_fixture_root
from tools.hostbuild_disk import StageFile


DOOM = Path("kernel/doom")
SOURCE_ISOS = (("s.iso", "/src"), ("d.iso", "/src/kernel/doom"))
PLAN_ISO = ("p.iso", "/plan")
REQUEST_DIRECTORY = Path("jobs")
ASSET_DIRECTORY = "assets"
ASSET_ROOT = f"{PLAN_ISO[1]}/{ASSET_DIRECTORY}"
MEDIA_BUILD = "cupidbuild-media.elf"
INSTALLED_ROOT = "/home/project"
INSTALLED_BUILD_NAME = "build"
INSTALLED_BUILD = f"{INSTALLED_ROOT}/{INSTALLED_BUILD_NAME}"
WORK_DISK_MIB = 384
WORK_DISK_PROJECT = Path("bootstrap/guest/workdisk")
WORK_DISK_WORKER = Path("build/guest-engine/cupidbuild-guest.elf")
WORK_DISK_TOOLS = {
    "/tools/cupidasm.elf": "cupidasm",
    "/tools/cupidbld.elf": "cupidbuild",
    "/tools/cupidc.elf": "cupidc",
    "/tools/cupiddis.elf": "cupiddis",
    "/tools/cupidld.elf": "cupidld",
    "/tools/cupidobj.elf": "cupidobj",
}
WORK_DISK_FILES = tuple(WORK_DISK_PROJECT / name for name in (
    "checkout.cc", "cupidbuild.job", "source.job", "link.job", "publish/cupidbuild.job", "publish/work.job",
))
CHECKOUT_INVENTORY = WORK_DISK_PROJECT / "source-files.lst"
CHECKOUT_ROOT_FILES = {"LICENSE", "Makefile", "README.md", "link.ld"}
CHECKOUT_SOURCE_ROOTS = {
    "boot", "bootstrap", "cupidos-txt", "demos", "src",
    "tests", "toolchain", "tools",
}
CHECKOUT_SOURCE_SUFFIXES = {
    ".asm", ".c", ".cc", ".css", ".ctxt", ".cup", ".h", ".html", ".inc", ".job", ".json", ".layout",
    ".ld", ".manifest", ".md", ".mk", ".py", ".s", ".sh", ".txt",
}
PROJECT_LAYOUT = Path("bootstrap/guest/kernel.layout")
BUILD_STEP_LIMIT = 512
OBJECT_LIST_LIMIT = 256
INSTALL_INCLUDE_OPTIONS = ("include /src/kernel", "include /src/kernel/core", "include /src/kernel/fs")
KERNEL_BUILD_FILES = frozenset(map(Path, (
    "src/boot/boot.asm", "link.ld", "kernel/cpu/ksyms.h", "kernel/core/types.h",
)))


def object_name(source: str) -> str:
    return Path(source).with_suffix(".o").as_posix()


def media_plan_files(steps: tuple[tuple[str, bytes, bytes], ...], *,
                     request_root: bytes = b"/plan/jobs/") -> dict[Path, bytes]:
    for _, name, _ in steps:
        if not re.fullmatch(rb"[A-Za-z0-9][A-Za-z0-9._-]*", name):
            raise ValueError(f"invalid media job name {name!r}")
    jobs = tuple((operation, f"{index // 64:02}/".encode("ascii") + name, contents)
                 for index, (operation, name, contents) in enumerate(steps))
    plan = build_plan_manifest(jobs, request_root=request_root)
    files = {REQUEST_DIRECTORY / name.decode("ascii"): contents for _, name, contents in jobs}
    if len(files) != len(jobs):
        raise ValueError("the guest plan repeats a job path")
    files[Path("cupidbuild.job")] = plan
    return files


def installation_request(source: str, contents: bytes, directory: str = "/home") -> tuple[str, bytes]:
    destination = Path(source).name
    first_line, _, arguments = contents.partition(b"\n")
    if first_line != f"/home/{source}".encode("ascii") or not arguments:
        raise ValueError(f"invalid installation job for {source}")
    return destination, f"{directory}/{destination}\n".encode("ascii") + arguments


def publish_plan_iso(publisher: Path, root: Path, output: Path,
                     steps: tuple[tuple[str, bytes, bytes], ...],
                     asset_input: tuple[Path, tuple[str, ...]] | None = None) -> int:
    plan_files = media_plan_files(steps)
    asset_paths = {}
    if asset_input:
        asset_root, members = asset_input
        asset_paths[ASSET_DIRECTORY] = asset_root
        asset_paths.update((f"{ASSET_DIRECTORY}/{member}", asset_root / member) for member in members)
    with tempfile.TemporaryDirectory(dir=output.parent, prefix="plan-inputs-") as temporary:
        staging = Path(temporary)
        for relative, contents in plan_files.items():
            destination = staging / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(contents)
        return publish_source_iso(publisher, root, BUILD / "cupidc-engine.elf", output,
                                  (*iso_members(plan_files.keys()), *asset_paths),
                                  source_directory=staging, source_overrides=asset_paths)


def image_options(image_mib: int | None, stage_assets: bool) -> tuple[str, ...]:
    options = (f"image {image_mib}",) if image_mib is not None else ()
    if stage_assets:
        options += ("stage disk-assets",)
    return options


def source_plan(root: Path, temporary_objects: bool, *, installed_tree: bool = False,
                image_mib: int | None = None, stage_assets: bool = False):
    objects = production_objects(root)[:-1]
    if len(set(objects)) != len(objects):
        raise ValueError("the kernel link repeats a pass-one object")
    product_dir = INSTALLED_BUILD if installed_tree else "/home"
    output_root = "/tmp" if temporary_objects else product_dir
    aliases = {name: f"{output_root}/i{index:03}.o" for index, name in enumerate(objects)}
    steps = []
    files = set(KERNEL_BUILD_FILES) | set(map(Path, INSTALL_HEADERS))
    assets = set()
    references = {}
    built = set()
    source_root = INSTALLED_ROOT if installed_tree else "/src"
    source_option = ("root .",) if installed_tree else ()
    output_option = (f"output {INSTALLED_BUILD_NAME}",) if installed_tree else ()
    disk_option = image_options(image_mib, stage_assets)

    def add(operation: str, name: str, contents: bytes) -> None:
        steps.append((operation, name.encode("ascii"), contents))

    def add_lists(operation: str, prefix: str, entries: Iterable[tuple[str, str, str]],
                  header: Callable[[str], tuple[str, ...]]) -> None:
        index = 0
        for key, group in groupby(entries, key=lambda entry: entry[0]):
            options = header(key)
            while batch := tuple(islice(group, OBJECT_LIST_LIMIT)):
                paths = tuple(path for _, source, obj in batch for path in (source, obj))
                add(operation, f"{prefix}{index}.job", job_contents(*options, *paths))
                index += 1

    def output(name: str) -> str:
        if name in built or name not in aliases:
            raise ValueError(f"unexpected source-plan object {name}")
        built.add(name)
        alias = aliases[name]
        if not temporary_objects:
            references[alias.removeprefix("/home/")] = root / name
        return alias

    for index, source in enumerate(ASSEMBLY_SOURCES.values()):
        files.add(Path(source))
        add("assemble", f"a{index}.job",
            job_contents(f"{source_root}/{source}", output(object_name(source))))

    trampoline, raw = RAW_PRODUCTS["smp-trampoline"]
    files.add(Path(trampoline))
    smp_path = f"{product_dir}/smp.bin"
    add("raw", "smp.job", job_contents(f"{source_root}/{trampoline}", smp_path, "smp-trampoline"))
    add("object", "wrap-smp.job",
        job_contents(smp_path, output(TRAMPOLINE_OBJECT), "wrap-readonly", "smp_trampoline"))
    references[smp_path.removeprefix("/home/")] = root / raw

    for index, (source, contents) in enumerate(installation_jobs(root).items()):
        destination, job = installation_request(source, contents, product_dir)
        generated_path = f"{product_dir}/{destination}"
        add("install", f"i{index}.job", job)
        add("compile", f"install{index}.job", job_contents(
            generated_path, output(object_name(source)),
            *(option.replace("/src", source_root, 1) for option in INSTALL_INCLUDE_OPTIONS),
        ))
        references[generated_path.removeprefix("/home/")] = root / source

    asset_objects = []
    for obj, (source, mode) in production_assets(root).items():
        assets.add(Path(source))
        asset_objects.append((mode, f"/{source}", output(obj)))
    add_lists("asset-list", "asset", asset_objects,
              lambda mode: (mode, source_root if installed_tree else ASSET_ROOT))

    selected = {source: profile for source, profile in SOURCE_PROFILES.items() if object_name(source) in aliases}
    files.update(path.relative_to(root) for path in project_input_paths(root, selected))
    compiled_objects = [(profile, f"/{source}", output(object_name(source))) for source, profile in selected.items()]
    add_lists("compile-list", "source", compiled_objects,
              lambda profile: (*source_option, *profile_options(profile), "sources"))

    if missing := aliases.keys() - built:
        raise ValueError(f"no guest source job for {', '.join(sorted(missing))}")
    steps.append(("kernel", b"kernel.job", job_contents(*source_option, *output_option, *disk_option, *aliases.values())))
    step_count = len(steps) + int(installed_tree)
    if step_count > BUILD_STEP_LIMIT:
        raise ValueError(f"{step_count} steps exceed the guest plan limit")
    doom = {path for path in files if path.is_relative_to(DOOM)}
    inputs = ((root, iso_members((files - doom) | {DOOM})),
              (root / DOOM, iso_members({path.relative_to(DOOM) for path in doom})),
              (root, iso_members(assets)))
    print(f"Staging {len(files | assets)} source files for {step_count} guest steps "
          f"and {len(built)} pass-one objects.")
    return tuple(steps), inputs, references


def project_layout(root: Path) -> bytes:
    """Check the native layout against the current production recipes."""
    objects = production_objects(root)[:-1]
    roles = {}
    lines = ["cupid-kernel 1"]

    for source, request in installation_jobs(root).items():
        _, kind, *options = request.decode("ascii").splitlines()
        roles[object_name(source)] = (kind, source)
        lines.extend((kind, *options, "end"))
    for profile in dict.fromkeys(SOURCE_PROFILES.values()):
        lines.extend((profile, *profile_options(profile), "end"))
    for source, profile in SOURCE_PROFILES.items():
        if object_name(source) in objects:
            roles[object_name(source)] = (profile, source)
    for source in ASSEMBLY_SOURCES.values():
        roles[object_name(source)] = ("assemble", source)
    roles[TRAMPOLINE_OBJECT] = ("trampoline", RAW_PRODUCTS["smp-trampoline"][0])
    roles.update((obj, (mode, source)) for obj, (source, mode) in production_assets(root).items())

    if set(roles) != set(objects) or len(set(objects)) != len(objects):
        raise ValueError("the layout and production pass-one objects differ")
    lines.append("objects")
    for obj in objects:
        role, source = roles[obj]
        lines.append(f"{role} /{source}")
    return job_contents(*lines)


def native_plan_files(root: Path, *, temporary_objects: bool, image_mib: int | None,
                      stage_assets: bool) -> dict[Path, bytes]:
    layout = (root / PROJECT_LAYOUT).read_bytes()
    if layout != project_layout(root):
        raise ValueError("kernel layout differs from production. Run --write-project-layout and review the changes.")
    options = ("objects tmp",) if temporary_objects else ()
    return {
        PROJECT_LAYOUT: layout,
        Path("cupidbuild.job"): job_contents("project-kernel", "kernel-project.job"),
        Path("kernel-project.job"): job_contents(PROJECT_LAYOUT.as_posix(), *options,
                                                *image_options(image_mib, stage_assets)),
    }


def tracked_checkout_inventory(root: Path) -> bytes:
    # A linked Windows worktree stores a drive path in .git even under WSL.
    prefix = ["git"]
    if (root / ".git").is_file():
        from tools.build_graph_audit import _wsl_worktree_git_prefix
        prefix = _wsl_worktree_git_prefix(root.resolve()) or prefix
    tracked = subprocess.check_output([*prefix, "ls-files", "-z"], cwd=root)
    files = set()
    for name in tracked.decode("utf-8").split("\0")[:-1]:
        path = PurePosixPath(name)
        if name in CHECKOUT_ROOT_FILES or (
            path.parts[0] in CHECKOUT_SOURCE_ROOTS and
            (path.name == "Makefile" or path.suffix.lower() in CHECKOUT_SOURCE_SUFFIXES)
        ):
            files.add(path)
    return job_contents(*(path.as_posix() for path in ordered_sources(files)))


def checkout_source_paths(root: Path) -> set[Path]:
    inventory = (root / CHECKOUT_INVENTORY).read_bytes()
    if (root / ".git").exists() and inventory != tracked_checkout_inventory(root):
        raise ValueError(f"{CHECKOUT_INVENTORY} differs from tracked sources. Run --write-checkout-inventory.")
    files = set()
    for name in inventory.decode("ascii").split("\n")[:-1]:
        parts = name.split("/")
        if any(part in ("", ".", "..") for part in parts) or any(c in name for c in "\\:\0\r"):
            raise ValueError(f"invalid checkout source path: {name!r}")
        path = Path(*parts)
        if path in files or path == CHECKOUT_INVENTORY:
            raise ValueError(f"repeated checkout source path: {name!r}")
        files.add(path)
    if not files or not inventory.endswith(b"\n"):
        raise ValueError(f"invalid checkout source inventory: {CHECKOUT_INVENTORY}")
    return {CHECKOUT_INVENTORY, *files}


def work_disk_tool_files(root: Path) -> dict[str, Path]:
    return {path: root / WORK_DISK_WORKER.with_name(f"{tool}-guest.elf")
            for path, tool in WORK_DISK_TOOLS.items()}


def work_disk_tool_sources() -> dict[str, str]:
    output = f"{INSTALLED_ROOT}/{PROJECT_DIRECTORY.as_posix()}/build"
    return {path: f"{output}/{tool}.elf" for path, tool in WORK_DISK_TOOLS.items()}


def work_disk_inventory(files: list[tuple[bytes, bytes]], asset_paths: Iterable[str],
                        *, install_tools: bool = False) -> tuple[tuple[bytes, bytes], ...]:
    project = INSTALLED_ROOT.removeprefix("/home/")
    directory = f"{project}/{WORK_DISK_PROJECT.as_posix()}"
    assets = [f"{INSTALLED_BUILD}/checkout.sys", "/homefs.sys",
              f"{INSTALLED_ROOT}/{PROJECT_DIRECTORY.as_posix()}/build/cupidbuild.elf", "/b"]
    if install_tools:
        for path, source in work_disk_tool_sources().items():
            assets.extend((source, path))
    for path in asset_paths:
        assets.extend((f"/disk{path}", path))
    staging = f"{directory}/publish/assets.lst".encode("ascii")
    inventory = f"{directory}/files.lst".encode("ascii")
    names = [name for name, _ in files] + [staging, inventory]
    prefix = f"{project}/".encode("ascii")
    members = b"".join(name.removeprefix(prefix) + b"\n" for name in names)
    return ((staging, job_contents(*assets)), (inventory, members))


def checkout_names(root: Path) -> dict[Path, Path]:
    """Map compiler names to the one editable path installed on a native work disk."""
    manifest = root / "bootstrap/host/source-paths.txt"
    if not manifest.exists():
        return {}
    names = {}
    targets = set()
    for line in manifest.read_text(encoding="ascii").splitlines():
        old, new = line.split(" ")
        for path in (old, new):
            if not re.fullmatch(r"[a-zA-Z0-9_.-]+(?:/[a-zA-Z0-9_.-]+)*", path) or ".." in path.split("/"):
                raise ValueError(f"invalid source mapping: {line}")
        if Path(old) in names or Path(new) in targets or not new.startswith(
                ("src/", "toolchain/", "tests/fixtures/iso9660/")):
            raise ValueError(f"ambiguous source mapping: {line}")
        names[Path(old)] = Path(new)
        targets.add(Path(new))
    if list(names) != sorted(names, key=lambda p: p.as_posix()):
        raise ValueError("source map must be sorted by logical name")
    return names


def checkout_files(root: Path, sources: Collection[Path], *,
                   include_assets: bool = False) -> list[tuple[Path, Path]]:
    names = checkout_names(root)
    logical = {target: source for source, target in names.items()}
    installed = {names.get(path, path) for path in sources}
    if include_assets:
        # Kernel recipes omit the font license and the binary ISO fixtures.
        installed.update(path for path in logical
                         if path.is_relative_to("src/assets") or path.is_relative_to("tests/fixtures/iso9660"))
    return [(path, path if (root / path).is_file() else logical.get(path, path))
            for path in ordered_sources(installed)]


def write_installed_tree(homefs: Path, root: Path, steps: tuple[tuple[str, bytes, bytes], ...],
                         sources: Collection[Path], native_plan: dict[Path, bytes] | None,
                         assets: list[tuple[str, str]], *, install_tools: bool = False) -> None:
    if native_plan is None:
        if len(steps) >= BUILD_STEP_LIMIT:
            raise ValueError(f"{len(steps) + 1} steps exceed the guest plan limit")
        plan = media_plan_files(steps, request_root=b"jobs/")
        manifest = Path("cupidbuild.job")
        plan[manifest] = job_contents("mkdir", INSTALLED_BUILD_NAME) + plan[manifest]
    else:
        plan = native_plan
    project = INSTALLED_ROOT.removeprefix("/home/")
    files = [(f"{project}/{path.as_posix()}".encode("ascii"), contents)
             for path, contents in plan.items()]
    pairs = (checkout_files(root, sources, include_assets=True) if native_plan is not None else
             [(path, path) for path in ordered_sources(sources)])
    files.extend((f"{project}/{target.as_posix()}".encode("ascii"), (root / source).read_bytes())
                 for target, source in pairs if target not in plan)
    if assets:
        pairs = [field for path, dest in assets for field in (f"/disk{path}", dest)]
        files.append((f"{project}/disk-assets".encode("ascii"), job_contents(*pairs)))
    if native_plan is not None:
        files.extend(work_disk_inventory(files, (path for path, _ in assets), install_tools=install_tools))
    write_homefs(homefs, tuple(files), user_bin=native_plan is not None)


def stage_installed_tree(scratch: Path, root: Path, image: Path,
                         steps: tuple[tuple[str, bytes, bytes], ...],
                         sources: Collection[Path], *staged: str, image_assets: tuple[StageFile, ...] = (),
                         native_plan: dict[Path, bytes] | None = None, disk_mib: int = 200,
                         install_tools: bool = False) -> None:
    # Replay media can carry files with names that do not fit FAT16.
    assets = [(f"/release/a{index}", asset.dest) for index, asset in enumerate(image_assets)]
    asset_media = [f"{asset.source}:{path}" for asset, (path, _) in zip(image_assets, assets)]
    homefs = scratch / "homefs.sys"
    write_installed_tree(homefs, root, steps, sources, native_plan, assets, install_tools=install_tools)
    worker = root / WORK_DISK_WORKER if native_plan is not None else BUILD / WORK_DISK_WORKER.name
    tools = work_disk_tool_files(root) if install_tools else {}
    create_disk(image, f"{homefs}:/homefs.sys", f"{worker}:/b",
                *(f"{source}:{path}" for path, source in tools.items()),
                *staged, *asset_media, production_root=root, disk_mib=disk_mib)


def replay(scratch: Path, root: Path, qemu: str, timeout: float,
           steps: tuple[tuple[str, bytes, bytes], ...],
           sources: tuple[tuple[str, str], ...],
           inputs: tuple[tuple[Path, tuple[str, ...]], ...],
           references: dict[str, Path], staged: tuple[str, ...] = (), *,
           asset_input: tuple[Path, tuple[str, ...]] | None = None) -> None:
    publisher = ROOT / "bootstrap/seeds/i386-linux/cupidbuild.elf"
    isos = []
    for (name, _), (source, members) in zip(sources, inputs, strict=True):
        iso = scratch / name
        if publish_source_iso(publisher, root, BUILD / "cupidc-engine.elf", iso, members,
                              source_directory=source):
            raise ValueError(f"could not publish {name}")
        isos.append(f"{iso}:/{name}")
    plan = scratch / PLAN_ISO[0]
    if publish_plan_iso(publisher, root, plan, steps, asset_input):
        raise ValueError(f"could not publish {plan.name}")
    isos.append(f"{plan}:/{plan.name}")
    image = scratch / "build.img"
    create_disk(image, *isos, f"{BUILD / MEDIA_BUILD}:/b", *staged, production_root=root)
    execute_kernel_plan(scratch, root, image, qemu, timeout, references, (*sources, PLAN_ISO))


def check(scratch: Path, root: Path, qemu: str, timeout: float, temporary_objects: bool) -> None:
    steps, inputs, references = source_plan(root, temporary_objects)
    sources, doom, assets = inputs
    replay(scratch, root, qemu, timeout, steps, SOURCE_ISOS, (sources, doom), references,
           asset_input=assets)


def installed_tree_inputs(root: Path, temporary_objects: bool, image_mib: int | None,
                          stage_assets: bool, native_project: bool):
    steps, inputs, references = source_plan(root, temporary_objects, installed_tree=True, image_mib=image_mib,
                                            stage_assets=stage_assets)
    sources = {(base / member).relative_to(root) for base, members in inputs for member in members
               if not (base / member).is_dir()}
    native_plan = native_plan_files(root, temporary_objects=temporary_objects, image_mib=image_mib,
                                    stage_assets=stage_assets) if native_project else None
    if native_plan is not None:
        sources.update(checkout_source_paths(root))
        sources.update(map(Path, USER_PROJECT_FILES))
        sources.update(WORK_DISK_FILES)
        sources.update(toolchain_project_files(root))
        sources.add(Path("bootstrap/guest/TOOLS.CTXT"))
        print(f"Staging the checked kernel layout from {PROJECT_LAYOUT}; CupidBuild will prepare the requests.")
    return steps, sources, native_plan, references


def prepare_installed_tree(scratch: Path, root: Path, image: Path, temporary_objects: bool,
                           *, image_mib: int | None, image_assets: tuple[StageFile, ...],
                           native_project: bool, disk_mib: int = 200,
                           install_tools: bool = False) -> dict[str, Path]:
    steps, sources, native_plan, references = installed_tree_inputs(
        root, temporary_objects, image_mib, bool(image_assets), native_project)
    stage_installed_tree(scratch, root, image, steps, sources, image_assets=image_assets,
                         native_plan=native_plan, disk_mib=disk_mib, install_tools=install_tools)
    return references


def checked_wad(path: Path) -> StageFile:
    source = path.resolve(strict=True)
    pointer = b"version https://git-lfs.github.com/spec/v1"
    with source.open("rb") as stream:
        header = stream.read(len(pointer))
    if header.startswith(pointer):
        raise ValueError(f"{source} is a Git LFS pointer. Run git lfs pull to fetch the WAD.")
    if len(header) < 12 or header[:4] not in (b"IWAD", b"PWAD"):
        raise ValueError(f"{source} does not have a WAD header")
    return StageFile(source, "/wads/freedoom1.wad")


def save_work_disk(destination: Path, root: Path, temporary_objects: bool, *,
                   image_mib: int, image_assets: tuple[StageFile, ...]) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".cupid-work-disk-", dir=destination.parent) as temporary:
        scratch = Path(temporary)
        image = scratch / "work.img"
        prepare_installed_tree(scratch, root, image, temporary_objects, image_mib=image_mib,
                               image_assets=image_assets, native_project=True, disk_mib=WORK_DISK_MIB,
                               install_tools=True)
        files = {"/homefs.sys": scratch / "homefs.sys", "/b": root / WORK_DISK_WORKER,
                 **work_disk_tool_files(root)}
        files.update((f"/release/a{index}", asset.source) for index, asset in enumerate(image_assets))
        for path, source in files.items():
            if read_disk_file(image, path) != source.read_bytes():
                raise ValueError(f"working disk {path} differs from {source}")
        image.replace(destination)
    print(f"Saved the Cupid OS source work disk to {destination}")


def check_installed(scratch: Path, root: Path, qemu: str, timeout: float, temporary_objects: bool,
                    *, image_mib: int | None = None, image_assets: tuple[StageFile, ...] = (),
                    native_project: bool = False, release_output: Path | None = None,
                    rebuild_worker: bool = False) -> None:
    if rebuild_worker and image_mib is None:
        raise ValueError("rebuilding CupidBuild requires a complete release image")
    image = scratch / "build.img"
    references = prepare_installed_tree(scratch, root, image, temporary_objects, image_mib=image_mib,
                                        image_assets=image_assets, native_project=native_project or rebuild_worker,
                                        disk_mib=WORK_DISK_MIB if rebuild_worker else 200)
    execute_kernel_plan(scratch, root, image, qemu, timeout, references,
                        project_directory=INSTALLED_ROOT, output_directory=INSTALLED_BUILD,
                        image_mib=image_mib, image_assets=image_assets, release_output=release_output,
                        rebuild_worker=rebuild_worker)


def verify_pass_one(scratch: Path, root: Path, objects: list[str]) -> None:
    checked = root / "kernel/kernel.elf.pass1"
    replayed = scratch / "checked-pass-one.elf"
    run_host_tool("cupidld", "-m", "elf_i386", "-T", root / "link.ld",
                  "-o", replayed, *(root / path for path in objects))
    if replayed.read_bytes() != checked.read_bytes():
        raise ValueError("staged objects differ from the checked pass-one link. Rebuild the reference kernel.")


def check_kernel_job(scratch: Path, root: Path, qemu: str, timeout: float, *,
                     installed_tree: bool = False, image_mib: int | None = None,
                     image_assets: tuple[StageFile, ...] = (), release_output: Path | None = None) -> None:
    objects = production_objects(root)[:-1]
    missing = [source for source in objects if not (root / source).is_file()]
    if missing:
        raise ValueError(f"checked pass-one objects are missing: {', '.join(missing)}")
    verify_pass_one(scratch, root, objects)
    aliases = tuple(f"/obj{index // 64}/i{index:03}.o" for index in range(len(objects)))
    staged = tuple(f"{root / source}:{alias}" for source, alias in zip(objects, aliases, strict=True))
    options = ("root .", f"output {INSTALLED_BUILD_NAME}") if installed_tree else ()
    options += image_options(image_mib, bool(image_assets))
    steps = (("kernel", b"kernel.job",
              job_contents(*options, *(f"/disk{alias}" for alias in aliases))),)
    print(f"Staging {len(objects)} checked pass-one objects for the guest kernel job.")
    if installed_tree:
        image = scratch / "build.img"
        stage_installed_tree(scratch, root, image, steps, KERNEL_BUILD_FILES, *staged,
                             image_assets=image_assets)
        execute_kernel_plan(scratch, root, image, qemu, timeout, {},
                            project_directory=INSTALLED_ROOT, output_directory=INSTALLED_BUILD,
                            image_mib=image_mib, image_assets=image_assets, release_output=release_output)
        return
    replay(scratch, root, qemu, timeout, steps, SOURCE_ISOS[:1],
           ((root, iso_members(KERNEL_BUILD_FILES)),), {}, staged)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--temporary-objects", action="store_true",
                      help="keep intermediate link objects in RAMFS")
    mode.add_argument("--link-only", action="store_true",
                      help="stage checked pass-one objects and run the guest kernel job")
    mode.add_argument("--check-project-layout", action="store_true",
                      help="check the installed kernel layout against the production recipes")
    mode.add_argument("--write-project-layout", action="store_true",
                      help="refresh the checked kernel layout from the production recipes")
    mode.add_argument("--write-checkout-inventory", action="store_true",
                      help="refresh the editable work disk inventory from tracked sources")
    parser.add_argument("--native-project", action="store_true",
                        help="prepare kernel requests in CupidBuild from the checked layout")
    parser.add_argument("--installed-tree", action="store_true",
                        help="put the project and build plan in HomeFS")
    parser.add_argument("--image-mib", type=int, help="build a complete disk in the installed project")
    parser.add_argument("--stage-iso", action="store_true", help="stage the checked hello.iso")
    parser.add_argument("--stage-wad", type=Path, help="stage a Freedoom WAD at /wads/freedoom1.wad")
    parser.add_argument("--release-output", type=Path, help="save the complete guest image after comparison and boot")
    parser.add_argument("--prepare-work-disk", type=Path,
                        help="save the bootable working disk with its source checkout and CupidBuild")
    parser.add_argument("--rebuild-worker", action="store_true",
                        help="build CupidBuild in the installed checkout, then use it to produce the release")
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=14400)
    args = parser.parse_args()
    if args.rebuild_worker:
        if (args.link_only or args.prepare_work_disk or args.check_project_layout
                or args.write_project_layout or args.write_checkout_inventory):
            parser.error("--rebuild-worker requires a full source rebuild")
        if args.image_mib is None:
            parser.error("--rebuild-worker requires the release size in --image-mib")
        args.native_project = args.installed_tree = True
    if args.prepare_work_disk:
        if (args.link_only or args.check_project_layout or args.write_project_layout
                or args.write_checkout_inventory or args.release_output):
            parser.error("--prepare-work-disk creates the native source disk and cannot run another mode")
        args.native_project = True
        args.installed_tree = True
        if args.image_mib is None:
            args.image_mib = 200
    if args.native_project and (not args.installed_tree or args.link_only):
        parser.error("--native-project requires an installed source rebuild")
    if args.image_mib is not None and not args.installed_tree:
        parser.error("--image-mib requires --installed-tree")
    if (args.stage_iso or args.stage_wad or args.release_output) and args.image_mib is None:
        parser.error("--stage-iso, --stage-wad, and --release-output require --image-mib")
    root = args.production_root.resolve()
    if args.write_checkout_inventory:
        (root / CHECKOUT_INVENTORY).write_bytes(tracked_checkout_inventory(root))
        print(f"Updated {CHECKOUT_INVENTORY}.")
        raise SystemExit(0)
    if args.write_project_layout or args.check_project_layout:
        expected = project_layout(guest_project_root(root))
        layout = root / PROJECT_LAYOUT
        if args.write_project_layout:
            layout.write_bytes(expected)
        elif layout.read_bytes() != expected:
            parser.error(f"{PROJECT_LAYOUT} differs from production. Run --write-project-layout and review the changes.")
        print(f"{PROJECT_LAYOUT} matches the production recipes.")
        raise SystemExit(0)
    image_assets = (StageFile(iso_fixture_root(root) / "hello.iso", "/hello.iso"),) if args.stage_iso else ()
    if args.stage_wad:
        try:
            image_assets += (checked_wad(args.stage_wad),)
        except (OSError, ValueError) as error:
            parser.error(str(error))
    # The staged tree has the Make recipes and objects, but no Git index.
    if args.native_project and in_checkout(root):
        checkout_source_paths(root)
    root = guest_project_root(root)
    if args.prepare_work_disk:
        save_work_disk(args.prepare_work_disk, root, args.temporary_objects,
                       image_mib=args.image_mib, image_assets=image_assets)
        raise SystemExit(0)
    with tempfile.TemporaryDirectory(prefix="cupid-kernel-source-plan-") as temporary:
        if args.link_only:
            check_kernel_job(Path(temporary), root, args.qemu, args.timeout,
                             installed_tree=args.installed_tree, image_mib=args.image_mib, image_assets=image_assets,
                             release_output=args.release_output)
        elif args.installed_tree:
            check_installed(Path(temporary), root, args.qemu, args.timeout, args.temporary_objects,
                            image_mib=args.image_mib, image_assets=image_assets, native_project=args.native_project,
                            release_output=args.release_output, rebuild_worker=args.rebuild_worker)
        else:
            check(Path(temporary), root, args.qemu, args.timeout, args.temporary_objects)
