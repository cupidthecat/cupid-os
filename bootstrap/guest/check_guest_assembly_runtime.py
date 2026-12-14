#!/usr/bin/env python3
## @file
#  @brief Rebuild and inspect the production ELF32 assembly objects in Cupid OS.
"""Assemble the production ELF32 assembly modules in Cupid OS."""

import argparse
from pathlib import Path
import tempfile

from check_guest_runtime import (
    BUILD,
    COMPILER_REAPED,
    ROOT,
    compare_homefs_files,
    create_disk,
    read_homefs,
    run,
    write_homefs,
)


ASSEMBLY_SOURCES = {
    "isr": "src/kernel/cpu/isr.asm",
    "switch": "src/kernel/scheduler/context_switch.asm",
    "raster": "src/kernel/doom/raster_i386.asm",
}

SHELL_REPL_SOURCE = """\
section .data
    invalid_line db "-", 34, "not arithmetic", 34, ";", 0
    valid_line db "6 * 7;", 0
    passed db "[asm-repl] PASS reject=1 result=42", 10, 0
    failed db "[asm-repl] FAIL", 10, 0

section .text
main:
    ; Align cdecl calls and leave room for the two result slots.
    sub esp, 28
    mov dword [esp], invalid_line
    call repl_eval
    cmp eax, -1
    jne .fail

    mov dword [esp], valid_line
    call repl_eval
    test eax, eax
    jne .fail

    lea eax, [esp + 16]
    mov [esp], eax
    lea eax, [esp + 20]
    mov [esp + 4], eax
    mov dword [esp + 8], 0
    call repl_consume_prompt_result
    cmp eax, 1
    jne .fail
    cmp dword [esp + 20], 1
    jne .fail
    cmp dword [esp + 16], 42
    jne .fail

    mov dword [esp], passed
    jmp .report
.fail:
    mov dword [esp], failed
.report:
    call serial_printf
    add esp, 28
    ret
"""


def check_shell_repl(scratch: Path, root: Path, qemu: str, timeout: float) -> None:
    source = scratch / "repl.asm"
    source.write_text(SHELL_REPL_SOURCE, encoding="ascii", newline="\n")
    disk = scratch / "repl.img"
    create_disk(disk, f"{source}:/repl.asm", production_root=root)
    result = r"\[asm-repl\] PASS reject=1 result=42"
    saved = (r"\[elf\] Loaded /tmp/r[.]elf as PID (?P<pid>[1-9][0-9]*).*?" + result
             + r".*?\[PROCESS\] PID (?P=pid) released CupidASM image lease")
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "4", "--cpu", "max",
        "--nic", "e1000", "--timeout", str(timeout), "--key-pause", "0.5",
        "--require-command-completion", "--image", str(disk),
        "--log", str(BUILD / "cupidasm-repl-runtime.log"),
        "--failure-pattern", r"\[asm-repl\] FAIL",
        "--setup-command", "as /disk/repl.asm",
        "--setup-success-pattern", result + r".*?\[asm\] JIT execution complete",
        "--setup-command", "as -o /tmp/r.elf /disk/repl.asm",
        "--setup-success-pattern", r"\[asm\] Wrote executable: /tmp/r[.]elf",
        "--setup-command", "exec /tmp/r.elf", "--setup-success-pattern", saved,
        "--command", "exec /tmp/r.elf", "--success-pattern", saved)


def assemble_production_objects(scratch: Path, root: Path, qemu: str,
                                timeout: float) -> dict[str, Path]:
    scratch.mkdir()
    homefs = scratch / "homefs.sys"
    write_homefs(homefs, (
        (b"cupidasm.job", b"/disk/isr.asm\n/home/isr.o\n"),
        (b"s", b"/disk/switch.asm\n/home/switch.o\n"),
        (b"r", b"/disk/raster.asm\n/home/raster.o\n"),
        (b"b", b"/disk/bad.asm\n/home/isr.o\n"),
    ))
    invalid = scratch / "bad.asm"
    invalid.write_bytes(b"[BITS 32]\nsection .text\ndb 0x0f\n")
    disk = scratch / "assembly.img"
    create_disk(disk, f"{homefs}:/homefs.sys", f"{invalid}:/bad.asm",
                f"{BUILD / 'cupidasm-guest.elf'}:/a",
                *(f"{root / source}:/{name}.asm" for name, source in ASSEMBLY_SOURCES.items()),
                production_root=root)
    completed = r"\[terminal\] command complete"
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--smp", "4", "--cpu", "max",
        "--nic", "e1000", "--timeout", str(timeout), "--key-pause", "0.5",
        "--require-command-completion", "--image", str(disk),
        "--log", str(BUILD / "kernel-assembly-runtime.log"),
        "--setup-command", "cd /home",
        "--setup-success-pattern", completed,
        "--setup-command", "exec /disk/a",
        "--setup-success-pattern", r"\[cupidasm-guest\] wrote /home/isr[.]o" + COMPILER_REAPED,
        "--setup-command", "cp s cupidasm.job",
        "--setup-success-pattern", completed,
        "--setup-command", "exec /disk/a",
        "--setup-success-pattern", r"\[cupidasm-guest\] wrote /home/switch[.]o" + COMPILER_REAPED,
        "--setup-command", "cp r cupidasm.job",
        "--setup-success-pattern", completed,
        "--setup-command", "exec /disk/a",
        "--setup-success-pattern", r"\[cupidasm-guest\] wrote /home/raster[.]o" + COMPILER_REAPED,
        "--setup-command", "cp b cupidasm.job",
        "--setup-success-pattern", completed,
        "--command", "exec /disk/a",
        "--success-pattern", r"\[cupidasm-guest\] object code check failed.*?"
        r"\[cupidasm-guest\] assembly failed: input" + COMPILER_REAPED)

    references = {f"{name}.o": (root / source).with_suffix(".o")
                  for name, source in ASSEMBLY_SOURCES.items()}
    matched = compare_homefs_files(read_homefs(disk), references)
    disk.unlink()
    objects = {}
    for name, reference in references.items():
        output = scratch / name
        output.write_bytes(matched[name])
        objects[reference.relative_to(root).as_posix()] = output
    return objects


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=600)
    parser.add_argument("--shell-repl-only", action="store_true",
                        help="check REPL calls from JIT and saved shell CupidASM")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="cupid-kernel-assembly-") as temporary:
        scratch = Path(temporary)
        root = args.production_root.resolve()
        if not args.shell_repl_only:
            assemble_production_objects(scratch / "assemble", root, args.qemu, args.timeout)
        check_shell_repl(scratch, root, args.qemu, args.timeout)


if __name__ == "__main__":
    main()
