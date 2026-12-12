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
SOURCE_TYPES = {".c", ".cc", ".h", ".asm", ".s", ".inc", ".cup", ".py", ".sh"}
HEADER_TYPES = {".c", ".cc", ".h", ".asm", ".s"}
GENERATED = {
    "bin/browser/gen_css_keywords.h", "bin/browser/gen_css_properties.h",
    "bin/browser/gen_media_features.h", "kernel/tls/tls_ca_bundle_data.cc",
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
    if path in GENERATED:
        return "generated"
    if name.parent.as_posix() == "kernel/doom/src" or path in AUDIO_IMPORTS:
        return "vendored"
    return "project"


def header_problem(path: str, data: bytes) -> str | None:
    """Flag missing or duplicate file tags. Only a reader can verify the prose."""
    tags = re.findall(rb"(?m)^[ \t;/*#]*[@\\]file\b[ \t]*([\w.-]*)", data)
    if len(tags) != 1:
        return f"{len(tags)} file tags"
    if tags[0] != PurePosixPath(path).name.encode():
        return "filename differs"
    if PurePosixPath(path).suffix.lower() in {".cc", ".c", ".h"}:
        if not re.search(rb"(?m)^[ \t/*]*[@\\]brief[ \t]+\S", data):
            return "missing brief"
    return None


def inventory(root: Path, paths: list[str], active: set[str]):
    directories = Counter()
    headers = Counter()
    large = []
    problems = []
    for path in sorted(paths):
        role = source_role(path)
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


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--headers", action="store_true", help="list files needing a header review")
    args = parser.parse_args()
    names = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT).decode().split("\0")
    audit = json.loads((ROOT / "docs/bootstrap/audits/active-build.json").read_bytes())
    dirs, headers, large, problems = inventory(ROOT, list(filter(None, names)),
                                               {row["path"] for row in audit["sources"]})
    print("Tracked sources by directory, including imports and generated files")
    for path, count in sorted(dirs.items()):
        print(f"{count:5} {path}")
    print("\nProject files with at least 2,000 lines")
    for active, lines, path in large:
        print(f"{lines:5} {'active' if active else 'other ':6} {path}")
    print("\nC, headers and assembly")
    for role, count in sorted(headers.items()):
        print(f"{count:5} {role}")
    print(f"{len(problems):5} project files with tag findings")
    if args.headers:
        for path, issue in problems:
            print(f"{path}  {issue}")


if __name__ == "__main__":
    main()
