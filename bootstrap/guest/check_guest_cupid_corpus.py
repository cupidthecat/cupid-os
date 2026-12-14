#!/usr/bin/env python3
"""Compile the embedded CupidC programs and run selected demos in Cupid OS."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from check_guest_runtime import BUILD, ROOT, create_disk, run
from tools.build_graph_preprocessor import include_directives
from tools.checkout_paths import build_input, in_checkout, path_map


AOT_START = re.compile(r"^\[cupidc\] AOT compile: (/(?:bin|demos/[^ /]+)/[^ ]+) -> (/tmp/p[0-9]+[.]elf)$", re.M)
AOT_WRITTEN = re.compile(r"^\[cupidc\] Wrote ELF: (/tmp/p[0-9]+[.]elf) ", re.M)
SUMMARY = re.compile(r"^\[cupid-corpus\] checked=([0-9]+) valid=([0-9]+)$", re.M)
INVALID = re.compile(r"^\[cupid-corpus\] invalid output index=([0-9]+)$", re.M)
MAX_SEQUENCE = 64  # Matches the CupidScript sequence limit in kernel/lang/cupidscript.h.
SHARED_EXTENSION_RESULTS = (
    ("/demos/cupidc/feature14_simd.cc", r"^PASS feature14_simd\r?$"),
    ("/demos/cupidc/feature16_asm_fpu.cc", r"^PASS feature16_asm_fpu\r?$"),
    ("/demos/cupidc/feature24_widetypes.cc", r"^PASS feature24_widetypes\r?$"),
)
FLOAT_RESULT = ("/demos/cupidc/feature12_float.cc", r"^PASS feature12_float\r?$")
DOUBLE_RESULT = ("/demos/cupidc/feature13_double.cc", r"^PASS feature13_double\r?$")
TOP_LEVEL_RESULT = (
    "/demos/cupidc/feature2_top_level.cc", r"\[print_int\] num=42 .*?\[print_int\] num=42 ",
)
CLASS_RESULT = ("/demos/cupidc/feature3_class.cc", r"\[print_int\] num=25 ")
ALLOCATION_RESULT = ("/demos/cupidc/feature7_new_del.cc", r"^feature7_new_del: PASS\r?$")
REGISTER_HINT_RESULT = ("/demos/cupidc/feature8_reg_noreg.cc", r"\[print_int\] num=42 ")
JIT_EXTENSION_RESULTS = (
    TOP_LEVEL_RESULT,
    CLASS_RESULT,
    ("/demos/cupidc/feature6_exe.cc", r"\[print_int\] num=42 "),
    ALLOCATION_RESULT,
    REGISTER_HINT_RESULT,
    FLOAT_RESULT,
    DOUBLE_RESULT,
    ("/demos/cupidc/feature25.cc", r"^\[feature25\] PASS .*\r?$"),
    *SHARED_EXTENSION_RESULTS,
)
AOT_EXTENSION_RESULTS = (
    FLOAT_RESULT,
    ("/demos/cupidc/feature13_derived_aot.cc", r"^\[feature13-derived-aot\] PASS score=41 once=2 zero=0x80000000\r?$"),
    DOUBLE_RESULT,
    *SHARED_EXTENSION_RESULTS,
    TOP_LEVEL_RESULT,
    CLASS_RESULT,
    ALLOCATION_RESULT,
    REGISTER_HINT_RESULT,
)
MOVE_FIXTURE = b"move contents\n"
MOVE_SETUP = """mkdir /tmp/from
mkdir /tmp/to
cp /disk/mv.txt /tmp/from/note.txt
cd /tmp/from
mv ./note.txt ../to/
mv missing.txt ../to/note.txt
"""


def embedded_sources(root: Path) -> tuple[str, ...]:
    output = subprocess.check_output(["make", "-s", "print-bootstrap-artifacts"], cwd=root, text=True)
    groups = [line.removeprefix("BIN_CC_SRCS=").split()
              for line in output.splitlines() if line.startswith("BIN_CC_SRCS=")]
    if len(groups) != 1 or not groups[0]:
        raise ValueError("Make did not report the embedded CupidC sources")
    sources = groups[0]
    required = {"bin/browser.cc", "bin/ctxt.cc", "bin/mv.cc", "bin/notepad.cc"}
    if (not required.issubset(sources) or len(set(sources)) != len(sources) or len(sources) > 1000
            or any(not re.fullmatch(r"bin/[A-Za-z0-9_]+[.]cc", source) for source in sources)):
        raise ValueError("Make reported an invalid embedded CupidC source list")
    notepad = build_input(root, "src/apps/bin/notepad.cc")
    includes = include_directives(notepad.read_text(encoding="utf-8"), "bin/notepad.cc")
    if not any(include.spelling == "/lib/cupidc/notepad/ctxt.cc" for include in includes):
        raise ValueError("Notepad must compile the embedded ctxt.cc fragment")
    return tuple(installed_program(source.removeprefix("bin/"))
                 for source in sources if source != "bin/ctxt.cc")


def installed_program(name: str) -> str:
    """Resolve the executable members of the checked install table."""
    if re.match(r"(?:feature|cupidc_test)[0-9]", name) or name in {
        "dglibc_test.cc", "test.cc", "test_fpaug.cc", "test_print.cc",
    }:
        return f"/demos/cupidc/{name}"
    if name in {"bmptest.cc", "gfxgui_test.cc", "gfxhandoff_exit.cc", "gfxhandoff_kill.cc", "gfxtest.cc"}:
        return f"/demos/graphics/{name}"
    if name == "kbdsub_test.cc":
        return f"/demos/input/{name}"
    return f"/bin/{name}"


def browser_fragment_count(root: Path) -> int:
    prefix = "src/apps/bin/browser/"
    expected = ({root / source for name, source in path_map(root).items()
                 if name.startswith(prefix) and name.endswith(".cc")}
                if in_checkout(root) else set((root / prefix).glob("*.cc")))
    included = set()
    pending = [build_input(root, "src/apps/bin/browser.cc")]
    while pending:
        owner = pending.pop()
        for include in include_directives(owner.read_text(encoding="utf-8"), owner.relative_to(root).as_posix()):
            if include.spelling is None:
                continue
            spelling = include.spelling
            if spelling.startswith("/lib/cupidc/browser/"):
                path = build_input(root, prefix + spelling.removeprefix("/lib/cupidc/browser/"))
            else:
                path = (owner.parent / spelling).resolve()
            if path in expected and path not in included:
                included.add(path)
                pending.append(path)
    if not expected or expected != included:
        missing = ", ".join(sorted(path.name for path in expected - included))
        raise ValueError(f"browser.cc does not include the full fragment list ({missing})")
    return len(included)


ELF_CHECK = r"""
// The shell writer reserves 128 bytes for the ELF32 and program headers.
// Read little-endian words, including each pair of 16-bit header fields.
int valid_shell_elf(U32 *h, U32 bytes) {
    if (h[0] != 0x464c457f || h[1] != 0x00010101 || h[4] != 0x00030002 ||
        h[5] != 1 || h[7] != 52 || h[10] != 0x00200034 || (h[11] != 1 && h[11] != 2))
        return 0;
    U32 *code = h + 13;
    if (code[0] != 1 || code[1] != 128 || code[2] != 0x01100000 || code[3] != code[2] ||
        !code[4] || code[4] > 0x100000 || code[5] != code[4] || code[6] != 5 || code[7] != 4)
        return 0;
    if (h[6] < code[2] || h[6] >= code[2] + code[4])
        return 0;
    U32 end = (128 + code[4] + 3) & ~3;
    if (h[11] == 1)
        return bytes == end;
    U32 *data = h + 21;
    return data[0] == 1 && data[1] == end && data[2] == 0x01200000 && data[3] == data[2] &&
           data[4] && data[4] <= 0x800000 && data[5] == data[4] && data[6] == 6 &&
           data[7] == 4 && bytes == end + data[4];
}
"""


def verifier_source(count: int) -> str:
    return ELF_CHECK + r"""
int check_move() {
    char stat_buffer[8];
    if (vfs_stat("/tmp/from/note.txt", stat_buffer) >= 0 ||
        vfs_stat("/tmp/to/note.txt", stat_buffer) >= 0)
        return 0;
    int fd = vfs_open("/tmp/moved.txt", 0);
    if (fd < 0)
        return 0;
    char contents[16];
    char *expected = "move contents\n";
    int count = vfs_read(fd, contents, sizeof(contents));
    vfs_close(fd);
    if (count != strlen(expected))
        return 0;
    for (int i = 0; i < count; i++) {
        if (contents[i] != expected[i])
            return 0;
    }
    return 1;
}

void main() {
    int invalid = 0;
    int index = 0;
    while (index < COUNT) {
        char path[14];
        U32 header[32];
        U32 info[2];
        strcpy(path, "/tmp/p000.elf");
        path[6] = '0' + index / 100;
        path[7] = '0' + (index / 10) % 10;
        path[8] = '0' + index % 10;
        int fd = vfs_open(path, 0);
        int size = -1;
        if (fd >= 0) {
            size = vfs_read(fd, header, sizeof(header));
            vfs_close(fd);
        }
        if (size != sizeof(header) || vfs_stat(path, info) < 0 ||
            !valid_shell_elf(header, info[0])) {
            serial_printf("[cupid-corpus] invalid output index=%d\n", index);
            invalid++;
        }
        index++;
    }
    if (check_move())
        serial_printf("[cupid-corpus] mv verified\n");
    serial_printf("[cupid-corpus] checked=%d valid=%d\n", index, index - invalid);
}
""".replace("COUNT", str(count))


def verify_transcript(transcript: str, sources: tuple[str, ...]) -> None:
    expected = [(source, f"/tmp/p{index:03}.elf") for index, source in enumerate(sources)]
    if AOT_START.findall(transcript) != expected:
        raise ValueError("guest AOT commands differ from the embedded source list")
    failures = [int(index) for index in INVALID.findall(transcript)]
    if failures:
        names = ", ".join(sources[index] if index < len(sources) else str(index) for index in failures)
        raise ValueError(f"guest AOT output missing or invalid for {names}")
    written = AOT_WRITTEN.findall(transcript)
    if written != [output for _, output in expected]:
        missing = [source for source, output in expected if output not in written]
        if missing:
            raise ValueError("guest did not finish writing " + ", ".join(missing))
        raise ValueError("guest ELF writes differ from the requested order")
    total = str(len(sources))
    if SUMMARY.findall(transcript) != [(total, total)]:
        raise ValueError("guest did not verify every embedded program")
    if "[cupid-corpus] mv verified" not in transcript:
        raise ValueError("guest did not verify the moved file")


def write_batches(scratch: Path, sources: tuple[str, ...]) -> tuple[list[str], list[str]]:
    stages = []
    setup = []
    commands = [f"ccc {source} -o /tmp/p{index:03}.elf" for index, source in enumerate(sources)]
    for start in range(0, len(commands), MAX_SEQUENCE):
        batch = commands[start:start + MAX_SEQUENCE]
        script = scratch / f"aot{start // MAX_SEQUENCE:02}.cup"
        script.write_text("\n".join(batch) + "\n", encoding="ascii", newline="\n")
        stages.append(f"{script}:/{script.name}")
        _, source, _, output = batch[-1].split()
        setup.extend(("--setup-command", f"cupid /disk/{script.name}", "--setup-success-pattern",
                      re.escape(f"[cupidc] AOT compile: {source} -> {output}")))
    return stages, setup


def jit_extension_commands(sources: tuple[str, ...]) -> list[str]:
    setup = []
    for source, result in JIT_EXTENSION_RESULTS:
        if source not in sources:
            raise ValueError(f"CupidC corpus is missing the JIT demo {source}")
        start = re.escape(f"[cupidc] JIT compile: {source}") + r"\r?\n"
        complete = r"\[cupidc\] JIT execution complete"
        setup.extend(("--setup-command", f"cc {source}", "--setup-success-pattern",
                      rf"{start}.*?{result}.*?{complete}"))
    return setup


def aot_extension_commands(sources: tuple[str, ...]) -> list[str]:
    setup = []
    for source, result in AOT_EXTENSION_RESULTS:
        if source not in sources:
            raise ValueError(f"CupidC corpus is missing the AOT demo {source}")
        output = f"/tmp/p{sources.index(source):03}.elf"
        path = re.escape(output)
        setup.extend(("--setup-command", f"exec {output}", "--setup-success-pattern",
                      rf"\[elf\] Loaded {path} as PID (?P<pid>[1-9][0-9]*).*?{result}.*?"
                      rf'\[PROCESS\] PID (?P=pid) "{path}" exiting'))
    return setup


def check(scratch: Path, root: Path, qemu: str, timeout: float, log: Path) -> None:
    sources = embedded_sources(root)
    fragments = browser_fragment_count(root)
    stages, setup = write_batches(scratch, sources)
    setup.extend(jit_extension_commands(sources))
    setup.extend(aot_extension_commands(sources))
    verifier = scratch / "check.cc"
    verifier.write_text(verifier_source(len(sources)), encoding="ascii", newline="\n")
    move = scratch / "move.cup"
    move.write_text(MOVE_SETUP, encoding="ascii", newline="\n")
    payload = scratch / "mv.txt"
    payload.write_bytes(MOVE_FIXTURE)
    move_program = f"/tmp/p{sources.index('/bin/mv.cc'):03}.elf"
    setup.extend(("--setup-command", "cupid /disk/move.cup", "--setup-success-pattern",
                  r"\[cupidc\] JIT compile: /bin/mv[.]cc.*?\[cupidc\] JIT execution complete",
                  "--setup-command", f"exec {move_program} /tmp/to/note.txt /tmp/moved.txt",
                  "--setup-success-pattern", rf"\[elf\] Loaded {re.escape(move_program)} as PID (?P<mv_pid>[1-9][0-9]*)"
                  r".*?\[PROCESS\] PID (?P=mv_pid) .*exiting"))
    image = scratch / "corpus.img"
    create_disk(image, *stages, f"{verifier}:/check.cc", f"{move}:/move.cup", f"{payload}:/mv.txt",
                production_root=root)
    log.parent.mkdir(parents=True, exist_ok=True)
    run("tools/gui_terminal_smoke.py", "--qemu", qemu, "--image", str(image), "--log", str(log),
        "--cpu", "max", "--smp", "4", "--key-pause", "0.60", "--timeout", str(timeout),
        "--failure-pattern", r"\[cupidc\] Cannot (?:create output file|finish ELF):",
        "--require-command-completion", *setup, "--command", "cc /disk/check.cc",
        "--success-pattern", rf"\[cupid-corpus\] checked={len(sources)} valid=[0-9]+")
    verify_transcript(log.read_text(encoding="utf-8", errors="replace"), sources)
    print(f"CupidC compiled {len(sources)} embedded programs, the Notepad fragment and {fragments} browser fragments.")
    print(f"The JIT passed {len(JIT_EXTENSION_RESULTS)} embedded language demos.")
    print(f"The loader ran {len(AOT_EXTENSION_RESULTS)} embedded AOT language demos.")
    print("JIT and AOT mv preserved the file contents across both moves.")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--production-root", type=Path, default=ROOT)
    parser.add_argument("--qemu", default="qemu-system-i386")
    parser.add_argument("--timeout", type=float, default=1500)
    parser.add_argument("--log", type=Path, default=BUILD / "private-corpus-runtime.log")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="cupid-guest-corpus-") as temporary:
        check(Path(temporary), args.production_root.resolve(), args.qemu, args.timeout, args.log.resolve())


if __name__ == "__main__":
    main()
