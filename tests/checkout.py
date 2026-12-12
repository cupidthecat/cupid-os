"""Use the same source fixtures in the checkout and the checked seed workspace."""

from functools import lru_cache
from pathlib import Path


@lru_cache(maxsize=None)
def _seed_names(root: Path) -> dict[str, str]:
    if (root / "toolchain/shared/ctool.cc").is_file():
        return {}
    rows = (root / "bootstrap/host/source-paths.txt").read_text(encoding="ascii").splitlines()
    return {physical: logical for logical, physical in (row.split() for row in rows)}


def source_file(root: Path, name: str) -> Path:
    """Select the layout once, so a missing file never selects a stale copy."""
    return root / _seed_names(root).get(name, name)


@lru_cache(maxsize=None)
def include_flags(root: Path, directory: str) -> tuple[str, ...]:
    """Expand a flat header directory into the directories that now own its headers."""
    if _seed_names(root):
        return ("-I", str(root / directory))
    rows = (root / "bootstrap/host/source-paths.txt").read_text(encoding="ascii").splitlines()
    owners = {str(root / Path(new).parent) for old, new in (row.split() for row in rows)
              if old.endswith(".h") and old.rpartition("/")[0] == directory}
    if not owners:
        raise ValueError(f"no headers in {directory}")
    return tuple(arg for owner in sorted(owners) for arg in ("-I", owner))
