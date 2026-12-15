"""Compare the kernel's sparse reduction with integer arithmetic."""

import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile
import unittest

from tests.checkout import source_file


ROOT = Path(__file__).resolve().parents[1]
PRIME = 2**256 - 2**224 + 2**192 + 2**96 - 1


def limbs(n):
    return "{" + ",".join(f"{(n >> shift) & 0xffffffff}u" for shift in range(0, 256, 32)) + "}"


class P256FieldTests(unittest.TestCase):
    def test_multiply_in_place(self):
        source = source_file(ROOT, "src/kernel/crypto/public_key/p256.cc")
        core = source_file(ROOT, "src/kernel/core/types.h").parent
        compiler = shlex.split(os.environ.get("CC", "clang" if os.name == "nt" else "cc"))
        edges = (0, 1, 2**32 - 1, 2**96, 2**224 - 1, PRIME - 2, PRIME - 1)
        cases = [(a, b) for a in edges for b in edges]
        rng = random.Random(256)
        cases.extend((rng.randrange(PRIME), rng.randrange(PRIME)) for _ in range(1024))
        rows = ["{" + ",".join(map(limbs, (a, b, a * b % PRIME))) + "}" for a, b in cases]
        with tempfile.TemporaryDirectory(prefix="cupid-field-") as directory:
            runner = Path(directory) / ("field.exe" if os.name == "nt" else "field")
            fixture = Path(directory) / "products.cc"
            fixture.write_text(
                '#include "p256.h"\n'
                'static p256_fe_t vectors[][3] = {\n' + ",\n".join(rows) + '\n};\n'
                'int main(void) {\n'
                '    for (unsigned i = 0; i < sizeof(vectors) / sizeof(vectors[0]); i++) {\n'
                '        p256_fe_mul(vectors[i][0], vectors[i][0], vectors[i][1]);\n'
                '        for (unsigned j = 0; j < 8; j++)\n'
                '            if (vectors[i][0][j] != vectors[i][2][j]) return 1;\n'
                '    }\n'
                '    return 0;\n'
                '}\n',
                encoding="ascii",
            )
            subprocess.run([*compiler, "-std=c11", "-x", "c", "-I", core, "-I", source.parent,
                            source, fixture, "-o", runner], check=True, timeout=30)
            subprocess.run([runner], check=True, timeout=10)
