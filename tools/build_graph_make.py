## @file build_graph_make.py
#  @brief Read expanded GNU Make rules and follow their dependencies.
"""Keep content and scheduling prerequisites separate in the build audit."""

from __future__ import annotations

import re
from dataclasses import dataclass, field

if __package__:
    from tools.build_graph_features import AuditError
else:
    from build_graph_features import AuditError


LINUX_BOOTSTRAP_SEED_INPUTS = (
    "bootstrap/seeds/i386-linux/manifest.json",
    "bootstrap/seeds/i386-linux/cupidasm.elf",
    "bootstrap/seeds/i386-linux/cupidc.elf",
    "bootstrap/seeds/i386-linux/cupiddis.elf",
    "bootstrap/seeds/i386-linux/cupidld.elf",
    "bootstrap/seeds/i386-linux/cupidobj.elf",
    "bootstrap/seeds/i386-linux/cupidbuild.elf",
)
WINDOWS_PRODUCTION_SEED_INPUTS = (
    "bootstrap/seeds/i386-windows/manifest.json",
    "bootstrap/seeds/release.json",
    "bootstrap/seeds/i386-windows/cupidasm.exe",
    "bootstrap/seeds/i386-windows/cupidc.exe",
    "bootstrap/seeds/i386-windows/cupiddis.exe",
    "bootstrap/seeds/i386-windows/cupidld.exe",
    "bootstrap/seeds/i386-windows/cupidobj.exe",
    "bootstrap/seeds/i386-windows/cupidbuild.exe",
)


@dataclass
class MakeRule:
    """One expanded target rule from GNU Make's database."""

    prerequisites: list[str] = field(default_factory=list)
    recipe: list[str] = field(default_factory=list)
    order_only_prerequisites: list[str] = field(default_factory=list)


def parse_make_rules(database: str) -> dict[str, MakeRule]:
    marker = "# Files"
    if marker not in database:
        raise AuditError("GNU Make database did not contain a Files section")

    rules: dict[str, MakeRule] = {}
    current_targets: list[str] = []
    in_files = False
    for raw_line in database.splitlines():
        line = raw_line.rstrip()
        if line == marker:
            in_files = True
            continue
        if not in_files:
            continue
        if line.startswith("# files hash-table stats:"):
            break
        if line.startswith("\t"):
            command = line.lstrip()
            for target in current_targets:
                rules[target].recipe.append(command)
            continue
        if not line or line[0].isspace() or line.startswith("#"):
            continue
        if ":" not in line:
            continue

        target_text, prerequisite_text = line.split(":", 1)
        if "=" in target_text:
            continue
        current_targets = target_text.split()
        normal_text, _, order_only_text = prerequisite_text.partition("|")
        prerequisites = [
            item
            for item in normal_text.split()
            if item != "FORCE"
        ]
        order_only = [
            item
            for item in order_only_text.split()
            if item != "FORCE" and item not in prerequisites
        ]
        for target in current_targets:
            rules[target] = MakeRule(
                prerequisites=list(prerequisites),
                order_only_prerequisites=list(order_only),
            )

    return rules


def reachable_rules(rules: dict[str, MakeRule], target: str) -> set[str]:
    if target not in rules:
        raise AuditError(f"GNU Make database has no target named {target!r}")
    reachable: set[str] = set()
    pending = [target]
    while pending:
        current = pending.pop()
        if current in reachable:
            continue
        reachable.add(current)
        rule = rules.get(current)
        if rule is None:
            continue
        pending.extend(
            prerequisite
            for prerequisite in [
                *rule.prerequisites, *rule.order_only_prerequisites
            ]
            if prerequisite in rules and prerequisite not in reachable
        )
    return reachable


def recipe_tokens(recipe: list[str]) -> list[str]:
    return [token for token in "\n".join(recipe).split() if token != "\\"]


def normalized_make_lines(source: str) -> list[str]:
    logical_source = re.sub(r"\\\r?\n[ \t]*", " ", source)
    return [
        " ".join(line.split())
        for line in logical_source.splitlines()
        if line.strip()
    ]
