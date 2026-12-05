#!/usr/bin/env python3
# Check the same report and publication behavior through the guest build worker.
from pathlib import Path
import subprocess
import tempfile

from check_guest_runtime import BUILD, HOST_SEED, ROOT
from guest_toolchain_sources import hosted_disassembly, job_contents


def check(scratch: Path) -> None:
    home = scratch / "home"
    home.mkdir()
    (home / "project").mkdir()
    (home / "project/cupidbuild.job").write_bytes(job_contents("disassemble", "inspect.job"))
    job = home / "project/inspect.job"
    report = home / "report.txt"
    pending = home / ".cupiddis-pending.txt"
    raw = home / "input.bin"
    raw.write_bytes(bytes.fromhex("b8 34 12 78 56 c3"))
    source = scratch / "entry.asm"
    source.write_bytes(b"BITS 32\nsection .text\nglobal _start\n_start:\n    ret\n")
    elf = home / "tool.o"
    pe = home / "tool.exe"
    seed = ROOT / HOST_SEED
    subprocess.run([seed / "cupidasm.elf", "-f", "elf32", source, "-o", elf], check=True, timeout=60)
    subprocess.run([seed / "cupidld.elf", "-m", "i386pe", "--text-address", "0x00401000",
                    "--entry", "_start", "-o", pe, elf], check=True, timeout=60)

    def inspect(data: bytes, detail: bytes, *options: str) -> None:
        job.write_bytes(data)
        result = subprocess.run(
            [BUILD / "cupidbuild-guest-linux-contract.elf", scratch, *options],
            check=True, capture_output=True, timeout=60,
        )
        if detail not in result.stdout:
            raise ValueError(f"Expected {detail!r}, got {result.stdout!r}")

    for source, mode, flags in (
        (elf, (), ("--all",)),
        (pe, ("pe32",), ("--all",)),
        (raw, ("raw16",), ("--raw", "--mode", "16", "--base", "0")),
        (raw, ("raw32",), ("--raw", "--mode", "32", "--base", "0")),
    ):
        inspect(job_contents("/home/" + source.name, "/home/report.txt", *mode),
                b"[cupidbuild-guest] build complete")
        if report.read_bytes() != hosted_disassembly(ROOT, source, *flags) or pending.exists():
            raise ValueError(f"Guest report differs for {source.name} {mode}")

    original = report.read_bytes()
    valid = job_contents("/home/input.bin", "/home/report.txt", "raw16")
    invalid = b"[cupiddis-guest] invalid request"
    failed = b"[cupiddis-guest] inspection failed: "
    for data, detail in (
        (job_contents("/home/input.bin", "/home/report.txt"), failed + b"input"),
        (job_contents("/home/tool.o", "/home/report.txt", "pe32"), failed + b"unsupported"),
        (job_contents("/home/missing", "/home/report.txt", "raw32"), failed + b"not_found"),
        (job_contents("/home/input.bin", "/home/input.bin", "raw16"), invalid),
        (job_contents("/home/input.bin", "/home/.cupiddis-pending.txt", "raw16"), invalid),
        (job_contents("/home/input.bin", "/tmp/.cupiddis-pending.txt", "raw16"), invalid),
        (job_contents("/home/input.bin", "/home/report.txt", "raw64"), invalid),
        (valid + b"extra\n", invalid),
    ):
        inspect(data, detail)
        if report.read_bytes() != original or pending.exists():
            raise ValueError(f"Rejected request changed the prior report: {data!r}")
    if raw.read_bytes() != bytes.fromhex("b8 34 12 78 56 c3"):
        raise ValueError("The disassembler overwrote its input")
    inspect(valid, failed + b"limit", "--fail-write")
    if report.read_bytes() != original or pending.exists():
        raise ValueError("Failed write changed the prior report or left a candidate")
    inspect(valid, b"[cupidbuild-guest] build complete")
    if report.read_bytes() != hosted_disassembly(ROOT, raw, "--raw", "--mode", "16", "--base", "0"):
        raise ValueError("A valid report did not replace the previous report after failures")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="cupid-guest-disassembler-") as temporary:
        check(Path(temporary))
    print("ELF32, PE32, raw16 and raw32 reports matched. Nine rejected jobs preserved the report.")
