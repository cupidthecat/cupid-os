## @file emitter.py
#  @brief Locate the shell compiler routines used by the instruction tests.
"""Build small native probes from the shell compiler definitions."""

from functools import cache
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile
import unittest

from tests.checkout import path_map, source_file


ROOT = Path(__file__).resolve().parents[2]


PARSER_SOURCES = tuple(
    source_file(ROOT, name)
    for name in path_map(ROOT).values()
    if name == "src/kernel/lang/cupidc/cupidc_parse.cc"
    or (name.startswith("src/kernel/lang/cupidc/parser/") and name.endswith(".cc"))
)


@cache
def _sources():
    elf = source_file(ROOT, "src/kernel/lang/cupidc/cupidc_elf.cc")
    return tuple(path.read_text(encoding="utf-8") for path in (*PARSER_SOURCES, elf))


def active_function(name):
    # Match a definition at file scope. A call or forward declaration can
    # appear first when another routine uses the same output helper.
    pattern = re.compile(
        rf"^(?:static )?\w+ {re.escape(name)}\([^;{{}}]*\) \{{.*?^\}}",
        re.MULTILINE | re.DOTALL,
    )
    definitions = [match for source in _sources() for match in pattern.findall(source)]
    if len(definitions) != 1:
        raise AssertionError(f"expected one definition of {name}, found {len(definitions)}")
    return definitions[0]


EMITTER_ERROR = """
static void cc_error(cc_state_t *cc, const char *message) {
    (void)message;
    cc->error = 1;
}
"""


def compiler_command():
    configured = os.environ.get("CC")
    if configured:
        command = shlex.split(configured, posix=os.name != "nt")
        if os.name == "nt":
            command = [
                token[1:-1]
                if len(token) >= 2
                and token[0] == token[-1]
                and token[0] in "\"'"
                else token
                for token in command
            ]
    else:
        candidates = (
            ("clang", "gcc", "cc")
            if os.name == "nt"
            else ("cc", "clang", "gcc")
        )
        command = next(
            (
                [resolved]
                for name in candidates
                if (resolved := shutil.which(name)) is not None
            ),
            [],
        )
    return command


def run_probe(harness):
    command = compiler_command()
    if not command:
        raise unittest.SkipTest("a host C compiler is required for the oracle")
    compiler = shutil.which(command[0])
    if not compiler and not Path(command[0]).is_file():
        raise AssertionError(f"configured C compiler was not found: {command[0]}")
    command[0] = compiler or command[0]
    return _probe_output(tuple(command), harness)


@cache
def _probe_output(command, harness):
    # Encoding and execution checks often use the same deterministic probe.
    # Keep only stdout. The generated source and executable are short-lived.
    with tempfile.TemporaryDirectory(prefix="cupidc-emitter-") as temporary:
        root = Path(temporary)
        source = root / "oracle.cc"
        executable = root / ("oracle.exe" if os.name == "nt" else "oracle")
        source.write_text(harness, encoding="utf-8")
        build = [
            *command, "-x", "c", "-std=c11", "-Wall", "-Wextra", "-Werror",
            str(source), "-o", str(executable),
        ]
        for argv in (build, [str(executable)]):
            result = subprocess.run(
                argv, cwd=ROOT, text=True, capture_output=True, timeout=30,
            )
            if result.returncode:
                raise AssertionError(
                    f"{argv[0]} exited with {result.returncode}\n"
                    + result.stdout + result.stderr
                )
        return result.stdout
