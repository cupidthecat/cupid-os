## @file integer_expressions.py
#  @brief Check short-circuit evaluation, integer constants and unsigned arithmetic.

import tempfile
from pathlib import Path


class IntegerExpressionCases:
    def test_logical_operators_short_circuit_and_normalize_scalar_values(self):
        self._assert_halfword_runtime(r"""
            int calls;
            int tick() { calls++; return 42; }
            int main() {
                U64 high = 0x100000000ULL;
                int n = 0;
                int *ptr = &n;
                if ((0 && tick()) != 0 || (9 || tick()) != 1 || calls) return 1;
                if ((high || tick()) != 1 || (-0.0 && tick()) != 0 || calls) return 2;
                if ((high && tick()) != 1 || (0.0f || tick()) != 1 || calls != 2) return 3;
                if ((ptr && -1.25f) != 1 || (0 || 0 && ++n) || n) return 4;
                if ((0 || ++n && high) != 1 || n != 1) return 5;
                if ((high && 0.0) || (0ULL || -0.0) || (0 || high) != 1) return 6;
                return 0;
            }
        """)

    def test_short_circuit_still_checks_both_operand_types(self):
        for expression in ("1 || v", "v && 0", "0 && v"):
            source = "int main() { float4 v; return " + expression + "; }"
            for aot in (False, True):
                with self.subTest(expression=expression, aot=aot), tempfile.TemporaryDirectory() as tmp:
                    result, _, _ = self._compile(Path(tmp), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("truth test requires a scalar operand", result.stderr)

    def test_constant_integer_expression_checks_every_arithmetic_operator(self):
        cases = (
            ("addition", "2147483647+1", "overflow"),
            ("subtraction", "(-2147483647-1)-1", "overflow"),
            ("multiplication", "65536*65536", "overflow"),
            ("division", "(-2147483647-1)/-1", "overflow"),
            ("negation", "-(-2147483647-1)", "overflow"),
            ("division by zero", "4/0", "division by zero"),
            ("decimal literal", "18446744073709551616ULL", "integer literal overflow"),
            (
                "hexadecimal literal",
                "0x10000000000000000ULL",
                "integer literal overflow",
            ),
        )
        for label, expression, diagnostic in cases:
            with self.subTest(operator=label), tempfile.TemporaryDirectory(
                prefix="private-cupidc-const-expression-operator-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code_path, _data_path = self._compile(
                    Path(temporary), f"char values[{expression}];"
                )
                self.assertEqual(
                    result.returncode,
                    2,
                    result.stdout + result.stderr,
                )
                self.assertIn(diagnostic, result.stderr)

    def test_uint32_maximum_integer_literals_remain_available(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-uint32-literal-edge-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code_path, data_path = self._compile(
                Path(temporary),
                "int decimal = 4294967295u; int hexadecimal = 0xffffffffu;",
            )
            data = data_path.read_bytes()
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertGreaterEqual(len(data), 8)
        self.assertEqual(data[:8], b"\xff" * 8)

    def test_hexadecimal_integer_literals_require_digits_and_recover(self):
        for literal in ("0x", "0xu"):
            with self.subTest(literal=literal), tempfile.TemporaryDirectory(
                prefix="private-cupidc-hex-digits-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code_path, _data_path = self._compile(
                    Path(temporary), f"int value={literal};"
                )
                self.assertEqual(
                    result.returncode,
                    2,
                    result.stdout + result.stderr,
                )
                self.assertIn("expected hexadecimal digits", result.stderr)

        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-hex-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code_path, data_path = self._compile_after_failure(
                Path(temporary),
                "int broken=0x;",
                "int recovered=7;",
            )
            self.assertEqual(
                result.returncode, 0, result.stdout + result.stderr
            )
            self.assertEqual(
                data_path.read_bytes()[:4],
                bytes.fromhex("07000000"),
            )

    def test_unsigned_constant_expressions_use_uint32_wraparound(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-unsigned-constant-expression-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code_path, data_path = self._compile(
                Path(temporary),
                "enum Edge {"
                " BelowSign=0x80000000u-1,"
                " AboveSign=0x7fffffffu+1u,"
                " Wrapped=0x80000000u*2u,"
                " Base=0x80000000u,"
                " BelowBase=Base-1"
                "};",
            )
            self.assertEqual(
                result.returncode, 0, result.stdout + result.stderr
            )
            data = data_path.read_bytes()
        self.assertGreaterEqual(len(data), 20)
        self.assertEqual(
            data[:20],
            bytes.fromhex(
                "ffffff7f 00000080 00000000 00000080 ffffff7f"
            ),
        )

    def test_unsigned_enumerators_and_unary_results_keep_their_type(self):
        result = self._compile_and_run(
            """
            enum RuntimeEdge { HighEnumerator = 0x80000000u };

            int main() {
              uint32_t high = 0x80000000u;
              if (!(HighEnumerator > 1u)) return 1;
              if ((double)HighEnumerator != 2147483648.0) return 2;
              if (!(~0u > 1u)) return 3;
              if (!(+high > 1u)) return 4;
              if (!(-1u > 1u)) return 5;
              if ((double)~0u != 4294967295.0) return 6;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsigned_relations_survive_local_and_parameter_loads(self):
        result = self._compile_and_run(
            """
            typedef unsigned int RuntimeU32;

            int compare_edges(RuntimeU32 high, RuntimeU32 low) {
              if (!(high >= low)) return 1;
              if (!(high > low)) return 2;
              if (low >= high) return 3;
              if (low > high) return 4;
              if (!(low <= high)) return 5;
              if (!(low < high)) return 6;
              return 0;
            }

            int main() {
              RuntimeU32 high = 0x80000000u;
              uint32_t low = 1u;
              return compare_edges(high, low);
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsigned_relations_survive_array_field_and_pointer_loads(self):
        result = self._compile_and_run(
            """
            typedef unsigned int RuntimeU32;
            typedef struct EdgeBox {
              RuntimeU32 value;
            } EdgeBox;

            RuntimeU32 edge_values[2];

            int pointer_is_above(RuntimeU32 *value, RuntimeU32 floor) {
              return *value > floor;
            }

            int main() {
              EdgeBox box;
              edge_values[0] = 0x80000000u;
              edge_values[1] = 0xffffffffu;
              box.value = edge_values[1];
              if (!(edge_values[0] >= 1u)) return 1;
              if (!(box.value > edge_values[0])) return 2;
              if (!pointer_is_above(&edge_values[0], 1u)) return 3;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsigned_division_remainder_and_right_shift_execute(self):
        result = self._compile_and_run(
            """
            int main() {
              uint32_t maximum = 0xffffffffu;
              uint32_t high_bit = 0x80000000u;
              uint32_t quotient = maximum;
              uint32_t shifted = high_bit;

              if (maximum / 2u != 2147483647u) return 1;
              if (maximum % 2u != 1u) return 2;
              if (high_bit >> 31u != 1u) return 3;

              quotient /= 2u;
              shifted >>= 31u;
              if (quotient != 2147483647u) return 4;
              if (shifted != 1u) return 5;

              if (-9 / 2 != -4) return 6;
              if (-9 >> 1 != -5) return 7;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_compound_right_shift_uses_the_promoted_left_operand_type(self):
        result = self._compile_and_run(
            """
            int main() {
              int negative = -8;
              unsigned int unsigned_count = 1u;
              unsigned int high_bit = 0x80000000u;
              int signed_count = 31;

              negative >>= unsigned_count;
              if (negative != -4) return 1;

              high_bit >>= signed_count;
              if (high_bit != 1u) return 2;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsigned_conditional_type_does_not_depend_on_arm_order(self):
        result = self._compile_and_run(
            """
            int main() {
              int choose_true = 1;
              if (!((choose_true ? 0xffffffffu : 1) > 2)) return 1;
              if (!((choose_true ? 1 : 0xffffffffu) < -1)) return 2;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_sizeof_produces_unsigned_size_t_arithmetic(self):
        result = self._compile_and_run(
            """
            int main() {
              return sizeof(int) - 5 > 1 ? 0 : 1;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_invalid_unsigned_type_specifiers_report_and_recover(self):
        cases = (
            (
                "floating type",
                "unsigned double broken;",
                "unsigned requires an integer type",
            ),
            (
                "conflicting signs",
                "signed unsigned int broken;",
                "type cannot be both signed and unsigned",
            ),
        )
        for name, source, diagnostic in cases:
            with self.subTest(name=name), tempfile.TemporaryDirectory(
                prefix=f"private-cupidc-unsigned-type-{name}-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code_path, _data_path = self._compile(
                    Path(temporary), source
                )
            self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
            self.assertIn(diagnostic, result.stderr)

        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-unsigned-type-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            root = Path(temporary)
            recovery, _code_path, _data_path = self._compile_after_failure(
                root,
                "unsigned double broken;",
                """
                int main() {
                  uint32_t high = 0x80000000u;
                  return high > 1u ? 0 : 1;
                }
                """,
            )
            self.assertEqual(
                recovery.returncode,
                0,
                recovery.stdout + recovery.stderr,
            )
            run_result = self._run_i386(root, int(recovery.stdout.strip()))
        self.assertEqual(
            run_result.returncode,
            0,
            run_result.stdout + run_result.stderr,
        )
