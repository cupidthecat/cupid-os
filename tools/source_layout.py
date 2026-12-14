## @file source_layout.py
#  @brief Inventory tracked source directories and large files for layout review.
"""Use the Git index for paths and the latest build audit for delivery roles."""

from __future__ import annotations

import argparse
from collections import Counter
import json
from pathlib import Path, PurePosixPath
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SOURCE_TYPES = {".c", ".cc", ".h", ".asm", ".s", ".inc", ".cup", ".py", ".sh", ".job"}
HEADER_TYPES = {".c", ".cc", ".h", ".asm", ".s"}
GENERATED = {
    "src/apps/bin/browser/gen_css_keywords.h", "src/apps/bin/browser/gen_css_properties.h",
    "src/apps/bin/browser/gen_media_features.h", "kernel/tls/tls_ca_bundle_data.cc",
    "toolchain/tests/cupidc_pp_active_cases.inc",
}
AUDIO_IMPORTS = {
    f"kernel/audio/{name}.{ext}" for name in ("memio", "mus2midi", "nuked_opl3")
    for ext in ("cc", "h")
}


def source_role(path: str) -> str | None:
    name = PurePosixPath(path)
    if name.parts[0] in {"TempleOS", "third_party"} or name.suffix.lower() not in SOURCE_TYPES:
        return None
    logical = path.removeprefix("src/") if path.startswith("src/kernel/") else path
    if logical in GENERATED or (
        name.parent.as_posix() == "src/apps/browser/style" and name.name.startswith("gen_")
    ):
        return "generated"
    if PurePosixPath(logical).parent.as_posix() == "kernel/doom/src" or logical in AUDIO_IMPORTS:
        return "vendored"
    return "project"


def destination(path: str, checkout_names: dict[str, str] | None = None) -> str:
    """Return the intended owner without changing checked compiler paths."""
    if checkout_names and path in checkout_names:
        return checkout_names[path]
    name = PurePosixPath(path)
    if path == "user/Makefile" or path == "kernel/doom/src/PROVENANCE.md":
        return f"src/{path}"
    if source_role(path) is None:
        return path
    base = name.parent.as_posix()
    if base == "kernel/core" and name.stem == "scheduler":
        return f"src/kernel/scheduler/legacy/{name.name}"
    if base == "kernel/gui" and name.stem in {"terminal_ansi", "notepad"} and name.suffix == ".cc":
        return f"src/kernel/gui/legacy/{name.name}"
    if base == "kernel/lang" and name.stem == "cupidc_runtime":
        return f"src/kernel/lang/runtime/{name.name}"
    if base == "drivers":
        return f"src/drivers/{name.stem}/{name.name}"
    if base == "kernel/usb":
        return f"src/drivers/usb/{name.name}"
    if base == "kernel/audio" and name.stem == "ac97":
        return f"src/drivers/audio/ac97/{name.name}"
    if base in {"kernel/gfx", "src/kernel/gfx/drawing"} and name.stem in {"gfx2d_assets", "gfx2d_icons"}:
        return f"src/kernel/gfx/assets/{name.name}"
    if base == "kernel/fs":
        if name.stem in {"blockdev", "blockcache", "loopdev"}:
            owner = "block"
        elif name.stem in {"fs", "vfs", "vfs_helpers"}:
            owner = "vfs"
        else:
            owner = name.stem.split("_")[0]
        return f"src/kernel/fs/{owner}/{name.name}"
    if name.parts[0] in {"kernel", "user"}:
        return f"src/{path}"
    if name.parts[0] == "bin":
        if name.name in {"old_cc2.cc", "old_cc2_single.cc", "build.cup"}:
            return f"src/apps/legacy/{name.name}"
        return f"src/apps/{name}"
    if base == "toolchain":
        prefix = name.stem.split("_")[0]
        tools = {"cupidasm", "cupidbuild", "cupidc", "cupiddis", "cupidld", "cupidobj"}
        owner = prefix if prefix in tools else "shared"
        if owner == "cupidbuild":
            for group in ("host", "disk", "source", "iso"):
                if name.stem.startswith(f"cupidbuild_{group}"):
                    return f"toolchain/cupidbuild/{group}/{name.name}"
        return f"toolchain/{owner}/{name.name}"
    return path


def pending_moves(paths: list[str], checkout_names: dict[str, str] | None = None) -> list[tuple[str, str]]:
    """Report conflicts even if they differ only in case on Windows."""
    owners = {}
    moves = []
    for path in sorted(paths):
        target = destination(path, checkout_names)
        previous = owners.setdefault(target.casefold(), path)
        if previous != path:
            raise ValueError(f"{previous} and {path} both map to {target}")
        if path != target:
            moves.append((path, target))
    return moves


def _leading_comments_only(prefix: bytes) -> bool:
    """Allow a license and shell directives, but stop at the first C token."""
    prefix = prefix.removeprefix(b"\xef\xbb\xbf")
    comments = re.compile(rb"\s+|//[^\r\n]*|/\*.*?\*/", re.S)
    pos = 0
    while pos < len(prefix):
        match = comments.match(prefix, pos)
        if not match:
            return False
        pos = match.end()
    return True


def header_problem(path: str, data: bytes) -> str | None:
    """Check file header structure. Only a reader can verify the prose."""
    tags = re.findall(rb"(?m)^[ \t;/*#]*[@\\]file\b[ \t]*([\w.-]*)", data)
    if len(tags) != 1:
        return f"{len(tags)} file tags"
    if tags[0] != PurePosixPath(path).name.encode():
        return "filename differs"
    filename = re.escape(tags[0])
    if PurePosixPath(path).suffix.lower() in {".asm", ".s"}:
        # Clang reads the i386 stack helper as AT&T assembly. The SMP
        # trampoline also ends in .S but uses CupidASM's NASM syntax.
        att = path == "tests/support/windows_i386_stack.S"
        marker = b"#" if att else b";"
        pattern = rb"(?m)^" + marker + rb" @file " + filename + rb"\r?\n" + marker + rb" @brief \S"
        if not re.search(pattern, data):
            return "expected hash assembly header" if att else "expected semicolon assembly header"
    else:
        block = re.search(rb"(?m)^/\*\*\r?\n \* @file " + filename + rb"\r?\n(.*?)\*/", data, re.S)
        if not block:
            return "expected Doxygen file block"
        if not _leading_comments_only(data[:block.start()]):
            return "place the file header before the first C token"
        if not re.match(rb" \* @brief \S[^\r\n]*\.\r?\n", block[1]):
            return "missing one-line brief"
        if not re.search(rb"(?m)^ \*\r?\n \* \S", block[1]):
            return "missing role paragraph"
    return None


def inventory(root: Path, paths: list[str], active: set[str], checkout_names: dict[str, str] | None = None):
    logical_names = {physical: logical for logical, physical in (checkout_names or {}).items()}
    directories = Counter()
    headers = Counter()
    large = []
    problems = []
    for path in sorted(paths):
        role = source_role(logical_names.get(path, path))
        if role is None:
            continue
        name = PurePosixPath(path)
        directories[str(name.parent)] += 1
        if name.suffix.lower() in HEADER_TYPES:
            headers[role] += 1
        if role != "project":
            continue
        data = (root / path).read_bytes()
        if name.suffix.lower() in HEADER_TYPES:
            issue = header_problem(path, data)
            if issue:
                problems.append((path, issue))
        lines = data.count(b"\n") + int(bool(data) and not data.endswith(b"\n"))
        if lines >= 2000:
            large.append((path in active, lines, path))
    return directories, headers, sorted(large, reverse=True), problems


COMPILER_TABLE = "static const cupidbuild_checkout_input_t cupidbuild_checkout_inputs[] = {"
GENERATED_INPUTS = {
    "kernel/cpu/ksyms_data.cc",
    "kernel/util/bin_programs_gen.cc",
    "kernel/util/docs_programs_gen.cc",
    "kernel/util/demos_programs_gen.cc",
}


def compiler_paths(text: str, names: dict[str, str]) -> str:
    """Bind each approved closure input to exactly one reviewed checkout name."""
    prefix, marker, tail = text.partition(COMPILER_TABLE)
    closures = re.findall(r"cupidbuild_compile_\w*closures\[\] = \{(.*?)\};", prefix, re.S)
    if len(closures) != 3 or not marker or not tail.strip().endswith("};"):
        raise ValueError("unexpected CupidBuild compile inventory")
    paths = set(re.findall(r'"([^"]+)"', "\n".join(closures)))
    if not GENERATED_INPUTS <= paths:
        raise ValueError("generated compiler inputs changed")
    entries = []
    seen = set()
    for logical in sorted(paths):
        physical = "src/" + logical if logical in GENERATED_INPUTS else names.get(logical, "")
        if (not re.fullmatch(r"(src|toolchain)(/[A-Za-z0-9_.-]+)+", physical)
                or set(physical.split("/")) & {".", ".."} or physical.casefold() in seen):
            raise ValueError(f"missing, invalid or repeated checkout path for {logical}")
        seen.add(physical.casefold())
        entries.append(f'    {{"{logical}", "{physical}"}},\n')
    return prefix + marker + "\n" + "".join(entries) + "};\n"


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--headers", action="store_true", help="list files needing a header review")
    parser.add_argument("--moves", action="store_true", help="print pending moves without editing files")
    parser.add_argument("--write-compiler-paths", action="store_true",
                        help="refresh CupidBuild's approved checkout inputs after a move")
    args = parser.parse_args()
    names = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")
    paths = list(filter(None, names))
    lines = (ROOT / "bootstrap/host/source-paths.txt").read_text(encoding="ascii").splitlines()
    checkout_names = dict(line.split() for line in lines)
    if len(checkout_names) != len(lines) or list(checkout_names) != sorted(checkout_names):
        raise ValueError("source map must have sorted, unique logical paths")
    if args.write_compiler_paths:
        path = ROOT / "toolchain/cupidbuild/cupidbuild_compile_inputs.inc"
        path.write_bytes(compiler_paths(path.read_text(encoding="ascii"), checkout_names).encode("ascii"))
        return
    if args.moves:
        for old, new in pending_moves(paths, checkout_names):
            print(f"{old} -> {new}")
        return
    audit = json.loads((ROOT / "docs/bootstrap/audits/active-build.json").read_bytes())
    dirs, headers, large, problems = inventory(
        ROOT, paths, {destination(row["path"], checkout_names) for row in audit["sources"]}, checkout_names
    )
    print("Tracked sources by directory, including imports and generated files")
    for path, count in sorted(dirs.items()):
        print(f"{count:5} {path}")
    print("\nProject files with at least 2,000 lines")
    for active, lines, path in large:
        print(f"{lines:5} {'active' if active else 'other ':6} {path}")
    print("\nC, headers and assembly")
    for role, count in sorted(headers.items()):
        print(f"{count:5} {role}")
    print(f"{len(problems):5} project files with header findings")
    if args.headers:
        for path, issue in problems:
            print(f"{path}  {issue}")


if __name__ == "__main__":
    main()
