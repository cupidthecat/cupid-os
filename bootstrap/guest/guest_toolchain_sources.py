## @file
#  @brief Share guest tool source order and behavior fixtures.

import os
from pathlib import Path
import subprocess


PROJECT_DIRECTORY = Path("bootstrap/guest/selfhost")


def job_contents(*lines: str) -> bytes:
    return ("\n".join(lines) + "\n").encode("ascii")


COMPILER_SOURCES = (
    *(f"toolchain/{name}.cc" for name in (
        "ctool", "elf32", "x86", "cupidc_pp", "cupidc_type", "cupidc_frontend",
        "cupidc_ir", "cupidc_emit",
    )),
    *(f"bootstrap/guest/{name}.cc" for name in (
        "cupidc_engine", "guest_job", "cupidc_guest", "cupidc_bundle",
    )),
    "toolchain/cupidobj.cc",
)


PEERS = {
    "cupidc": COMPILER_SOURCES,
    "cupidasm": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/x86.cc",
        "toolchain/cupidasm.cc", "toolchain/cupiddis.cc", "bootstrap/guest/guest_job.cc",
        "bootstrap/guest/cupidasm_guest.cc",
    ),
    "cupiddis": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/x86.cc",
        "toolchain/cupiddis.cc", "bootstrap/guest/guest_job.cc", "bootstrap/guest/cupiddis_guest.cc",
    ),
    "cupidld": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/cupidld.cc",
        "bootstrap/guest/guest_job.cc", "bootstrap/guest/cupidld_guest.cc",
    ),
    "cupidobj": (
        "toolchain/ctool.cc", "toolchain/elf32.cc", "toolchain/cupidobj.cc",
        "bootstrap/guest/guest_job.cc", "bootstrap/guest/cupidobj_guest.cc",
    ),
    "cupidbuild": (
        *COMPILER_SOURCES,
        "toolchain/cupidld.cc", "bootstrap/guest/cupidld_guest.cc", "bootstrap/guest/cupidbuild_guest.cc",
        "bootstrap/guest/cupidbuild_kernel.cc", "bootstrap/guest/cupidbuild_project.cc",
        "toolchain/cupidasm.cc", "toolchain/cupiddis.cc", "bootstrap/guest/cupidasm_guest.cc",
        "bootstrap/guest/guest_raw_assembly.cc", "bootstrap/guest/cupidinstall_guest.cc",
        "bootstrap/guest/cupidksyms_guest.cc", "bootstrap/guest/cupidobj_guest.cc",
        "bootstrap/guest/cupiddisk_guest.cc", "toolchain/fat16_stage.cc", "toolchain/fat16_names.cc",
        "bootstrap/guest/cupiddis_guest.cc",
    ),
}


def hosted_disassembly(root: Path, source: Path, *options: str) -> bytes:
    seed = ("i386-windows/cupiddis.exe" if os.name == "nt" else "i386-linux/cupiddis.elf")
    return subprocess.run(
        [root / "bootstrap/seeds" / seed, *options, source],
        cwd=root, check=True, capture_output=True, timeout=60,
    ).stdout


def peer_fixture(root: Path, build: Path, peer: str) -> tuple[tuple[tuple[str, bytes], ...], tuple[str, ...], tuple[str, Path]]:
    if peer == "cupidc":
        request = ("cupidc.job", job_contents("/toolchain/ctool.cc", "/home/check.o"))
        return (request,), (), ("check.o", build / "ctool.o")
    if peer in ("cupidasm", "cupidbuild"):
        source = root / "src/kernel/cpu/isr.asm"
        name = "asm.job" if peer == "cupidbuild" else "cupidasm.job"
        jobs = ((name, job_contents("/disk/in.asm", "/home/check.o")),)
        if peer == "cupidbuild":
            jobs += (("cupidbuild.job", job_contents("assemble", "/home/asm.job")),)
        return jobs, (f"{source}:/in.asm",), ("check.o", source.with_suffix(".o"))
    if peer == "cupiddis":
        request = job_contents("/disk/in.o", "/home/check.txt")
        return (("cupiddis.job", request),), (f"{root / 'src/kernel/cpu/isr.o'}:/in.o",), (
            "check.txt", build / "isr-disassembly.txt",
        )
    if peer == "cupidld":
        request = job_contents("/home/hello.elf", "0x01c00000", "_start", "/disk/in.o")
        return (("cupidld.job", request),), (f"{root / 'user/build/hello.o'}:/in.o",), (
            "hello.elf", root / "user/build/hello",
        )
    source = "file_example_JPG_1MB.jpg"
    request = job_contents("/disk/in.jpg", "/home/check.o", "wrap-jpeg", f"/{source}")
    return (("cupidobj.job", request),), (f"{root / source}:/in.jpg",), ("check.o", root / (source + ".o"))
