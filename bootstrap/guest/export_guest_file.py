#!/usr/bin/env python3
"""Copy a saved /home file out of a stopped Cupid OS work disk."""

import argparse
import os
from pathlib import Path
import tempfile

from check_guest_runtime import homefs_files, read_homefs


def export_file(image: Path, guest_path: str, destination: Path) -> None:
    if not guest_path.startswith("/home/"):
        raise ValueError("the saved file must be under /home")
    name = guest_path[len("/home/"):]
    if any(part in ("", ".", "..") for part in name.split("/")):
        raise ValueError("the saved file needs a canonical /home path")
    if destination.exists() and image.samefile(destination):
        raise ValueError("the destination is the source disk")
    prefix, size = homefs_files(read_homefs(image), {name})[name]
    with tempfile.TemporaryDirectory(prefix=".cupid-export-", dir=destination.parent) as directory:
        candidate = Path(directory) / "file"
        with candidate.open("xb") as output:
            output.write(prefix)
            output.truncate(size)
            output.flush()
            os.fsync(output.fileno())
        candidate.replace(destination)
    print(f"Exported {guest_path} to {destination} ({size} bytes).")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("guest_path")
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    export_file(args.image, args.guest_path, args.destination)
