## @file test_private_cupidc_remainder_assignment_emitter.py
#  @brief Check i386 arithmetic bytes from the linked shell compiler.

from pathlib import Path
import tempfile

from tests.private_cupidc.harness import PrivateCupidCHarness


class PrivateCupidCRemainderAssignmentEmitterTests(PrivateCupidCHarness):
    def _active_encoding(self, type_name, expression):
        source = f"""
            int main() {{
                {type_name} left = 93;
                {type_name} right = 7;
                {expression}
            }}
        """
        with tempfile.TemporaryDirectory() as temporary:
            result, code, _ = self._compile(Path(temporary), source)
            self.assertEqual(result.returncode, 0, result.stderr)
            return code.read_bytes()

    def test_emits_exact_signed_and_unsigned_remainder_sequences(self):
        for type_name, divide in (("int", "99f7f9"), ("unsigned int", "31d2f7f1")):
            for operation in ("/", "%"):
                expected = bytes.fromhex("89c189d8" + divide + ("89d0" if operation == "%" else ""))
                for expr in (f"return left {operation} right;",
                             f"left {operation}= right; return left;"):
                    with self.subTest(type_name=type_name, expr=expr):
                        code = self._active_encoding(type_name, expr)
                        self.assertEqual(code.count(expected), 1)
                        if operation == "/":
                            self.assertNotIn(expected + bytes.fromhex("89d0"), code)
