## @file
#  @brief Resolve editable inputs in a checkout or its staged seed workspace.

from functools import lru_cache
from pathlib import Path


@lru_cache(maxsize=None)
def in_checkout(root: Path) -> bool:
    return (root / "toolchain/shared/ctool.cc").is_file()


@lru_cache(maxsize=None)
def path_map(root: Path) -> dict[str, str]:
    rows = (root / "bootstrap/host/source-paths.txt").read_text(encoding="ascii").splitlines()
    return dict(row.split() for row in rows)


@lru_cache(maxsize=None)
def _seed_names(root: Path) -> dict[str, str]:
    return {physical: logical for logical, physical in path_map(root).items()}


def source_file(root: Path, name: str) -> Path:
    """Select the layout once, so a missing file never selects a stale copy."""
    return root / (name if in_checkout(root) else _seed_names(root).get(name, name))


def build_input(root: Path, name: str) -> Path:
    """Locate an input named by a Make recipe or guest job."""
    return root / (path_map(root).get(name, name) if in_checkout(root) else name)


def iso_fixture_root(root: Path) -> Path:
    """The manifest and all its inputs move together."""
    return build_input(root, "test_iso/fixtures.manifest").parent
