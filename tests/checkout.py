"""Use the same source fixtures in the checkout and the checked seed workspace."""

from functools import lru_cache
from pathlib import Path

from tools.checkout_paths import guest_project_root, in_checkout, path_map, source_file


@lru_cache(maxsize=None)
def include_flags(root: Path, directory: str) -> tuple[str, ...]:
    """Expand a flat header directory into the directories that now own its headers."""
    if not in_checkout(root):
        return ("-I", str(root / directory))
    owners = {str(root / Path(new).parent) for old, new in path_map(root).items()
              if old.endswith(".h") and old.rpartition("/")[0] == directory}
    if not owners:
        raise ValueError(f"no headers in {directory}")
    return tuple(arg for owner in sorted(owners) for arg in ("-I", owner))
