#!/usr/bin/env python3
## @file
#  @brief Rebuild and run a complete peer tool inside Cupid OS.
"""Rebuild a complete guest tool, then run it on a checked input."""

import argparse
import os
import re
from pathlib import Path
import tempfile

from guest_toolchain_sources import COMPILER_SOURCES, PEERS, hosted_disassembly, peer_fixture
from check_guest_runtime import (
    BUILD,
    BUILD_FAILURE_PATTERN,
    COMPILER_REAPED,
    HOST_SEED,
    ROOT,
    compare_homefs_files,
    create_disk,
    read_homefs,
    run,
)
from check_guest_source_plan import MEDIA_BUILD, PLAN_ISO, job_contents, publish_plan_iso


def fixture(root: Path, peer: str) -> tuple[tuple[tuple[str, bytes], ...], tuple[str, ...], tuple[str, Path]]:
    return peer_fixture(root, BUILD, peer)


def check(scratch: Path, root: Path, peer: str, qemu: str, timeout: float) -> None:
    sources = PEERS[peer]
    inputs = [f"/home/i{index}.o" for index in range(len(sources))]
    references = {"worker.elf": BUILD / f"{peer}-guest.elf"}
    pairs = tuple(path for source, obj in zip(sources, inputs, strict=True) for path in (f"/{source}", obj))
    references.update((Path(obj).name, BUILD / Path(source).with_suffix(".o").name)
                      for source, obj in zip(sources, inputs, strict=True))
    steps = (
        ("compile-list", b"sources.job", job_contents("sources", *pairs)),
        ("link", b"link.job", job_contents("/home/worker.elf", "0x01e00000", f"{peer}_guest_run", *inputs)),
    )
    plan = scratch / PLAN_ISO[0]
    publisher = ROOT / HOST_SEED / ("cupidbuild.exe" if os.name == "nt" else "cupidbuild.elf")
    if publish_plan_iso(publisher, root, plan, steps):
        raise ValueError("could not publish the peer build plan ISO")

    jobs, asset_inputs, (output, expected) = fixture(root, peer)
    if peer == "cupiddis":
        expected = scratch / expected.name
        expected.write_bytes(hosted_disassembly(root, root / "src/kernel/cpu/isr.o", "--all"))
    references[output] = expected
    success = rf"\[{peer}-guest\] wrote /home/{re.escape(output)}" + COMPILER_REAPED
    if peer == "cupidbuild":
        success = r"\[cupidasm-guest\] wrote /home/check[.]o.*?\[cupidbuild-guest\] build complete" + COMPILER_REAPED
    staged = []
    setup = []
    for index, (name, contents) in enumerate(jobs):
        alias = f"r{index}"
        request = scratch / alias
        request.write_bytes(contents)
        staged.append(f"{request}:/{alias}")
        setup.extend(("--setup-command", f"cp /disk/{alias} /home/{name}",
                      "--setup-success-pattern", r"\[terminal\] command complete"))

    image = scratch / "peer.img"
    create_disk(image, f"{BUILD / 'engsrc.iso'}:/s.iso", f"{plan}:/{plan.name}",
                f"{BUILD / MEDIA_BUILD}:/b", *asset_inputs, *staged, production_root=root)
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "1", "--cpu", "max",
        "--nic", "e1000", "--timeout", str(timeout), "--key-pause", "0.75",
        "--image", str(image), "--log", str(BUILD / f"self-host-{peer}.log"),
        "--require-command-completion", "--failure-pattern", BUILD_FAILURE_PATTERN,
        "--setup-command", "mount /disk/s.iso /src",
        "--setup-success-pattern", r"VFS: mounted 'iso9660' at '/src'",
        "--setup-command", f"mount /disk/{plan.name} {PLAN_ISO[1]}",
        "--setup-success-pattern", f"VFS: mounted 'iso9660' at '{PLAN_ISO[1]}'",
        "--setup-command", "exec /disk/b",
        "--setup-success-pattern", r"\[cupidbuild-guest\] build complete" + COMPILER_REAPED, *setup,
        "--command", "exec /home/worker.elf",
        "--success-pattern", success)
    compare_homefs_files(read_homefs(image), references)
    print(f"All {len(PEERS[peer])} {peer} worker objects and the runtime output matched.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tool", choices=PEERS)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=3600)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix=f"cupid-{args.tool}-self-host-") as temporary:
        check(Path(temporary), args.production_root.resolve(), args.tool, args.qemu, args.timeout)
