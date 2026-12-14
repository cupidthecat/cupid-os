## @file
#  @brief Collect the private CupidC native execution and ABI tests.

"""Private compiler execution contracts, grouped by language feature."""

import subprocess
import tempfile
from pathlib import Path

from tests.private_cupidc.harness import PrivateCupidCHarness
from tests.private_cupidc.integer_storage import IntegerStorageCases
from tests.private_cupidc.pointer_updates import PointerUpdateCases
from tests.private_cupidc.integer_expressions import IntegerExpressionCases
from tests.private_cupidc.wide_integers import WideIntegerCases
from tests.private_cupidc.storage_1 import Storage1Cases
from tests.private_cupidc.simd_1 import Simd1Cases
from tests.private_cupidc.simd_2 import Simd2Cases
from tests.private_cupidc.callbacks_1 import Callbacks1Cases
from tests.private_cupidc.callbacks_2 import Callbacks2Cases
from tests.private_cupidc.callbacks_3 import Callbacks3Cases
from tests.private_cupidc.callbacks_4 import Callbacks4Cases
from tests.private_cupidc.bindings_1 import Bindings1Cases
from tests.private_cupidc.floating_1 import Floating1Cases
from tests.private_cupidc.language_1 import Language1Cases
from tests.private_cupidc.calls_1 import Calls1Cases
from tests.private_cupidc.repl_1 import Repl1Cases

class PrivateCupidCCallAbiTests(
    IntegerStorageCases,
    PointerUpdateCases,
    IntegerExpressionCases,
    WideIntegerCases,
    Storage1Cases,
    Simd1Cases,
    Simd2Cases,
    Callbacks1Cases,
    Callbacks2Cases,
    Callbacks3Cases,
    Callbacks4Cases,
    Bindings1Cases,
    Floating1Cases,
    Language1Cases,
    Calls1Cases,
    Repl1Cases,
    PrivateCupidCHarness,
):
    def test_sessions_keep_expression_results_and_rollback_records_separate(self):
        result = subprocess.run(
            [self.driver, "--check-session-rollback"], capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr.count("nested program-symbol transaction"), 1)

    def test_code_overflow_rejects_partial_words_and_retains_the_first_error(self):
        result = subprocess.run(
            [self.driver, "--check-code-boundary"], capture_output=True, text=True, timeout=30,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stderr.count("code section overflow"), 2)

    def test_aot_writer_retries_short_writes_and_preserves_the_elf_bytes(self):
        source = "int main() { return 42; }"
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            reference, output, _ = self._compile(root, source, aot=True)
            self.assertEqual(reference.returncode, 0, reference.stderr)
            expected = output.read_bytes()
            result, output, _ = self._compile(root, source, aot=True, aot_write="partial")
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(output.read_bytes(), expected)

    def test_aot_writer_reports_failed_stalled_and_unclosed_output(self):
        source = "int main() { return 42; }"
        for mode in ("write-error", "stalled", "overreported", "close-error"):
            with self.subTest(mode=mode), tempfile.TemporaryDirectory() as temporary:
                result, _, _ = self._compile(
                    Path(temporary), source, aot=True, aot_write=mode,
                )
                self.assertEqual(result.returncode, 67, result.stderr)
                self.assertRegex(result.stderr, r"Cannot finish ELF: .*expected [1-9][0-9]* bytes, err=-[0-9]+")
                self.assertNotIn("Wrote ELF:", result.stderr)
