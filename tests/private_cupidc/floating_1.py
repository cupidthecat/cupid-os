## @file
#  @brief Check private CupidC floating-point expressions and calls.

"""Private compiler floating execution cases."""

from .harness import (Path, tempfile)

class Floating1Cases:
    def test_wide_integers_round_directly_to_each_floating_width(self):
        source = """
            float return_float(U64 value) { return value; }
            double take_double(double value) { return value; }

            int main() {
                I64 minimum = (I64)0x8000000000000000ULL;
                U64 maximum = 0xffffffffffffffffULL;
                U64 above_halfway = 0x8000008000000001ULL;
                float rounded = return_float(above_halfway);
                double exact_minimum = (double)minimum;
                double rounded_maximum = take_double(maximum);
                float negative = 0.0f;
                float *target = &negative;
                *target = minimum;

                if (*(U32 *)&rounded != 0x5f000001u) return 1;
                if (exact_minimum != -9223372036854775808.0) return 2;
                if (rounded_maximum != 18446744073709551616.0) return 3;
                if (*(U32 *)&negative != 0xdf000000u) return 4;
                return 0;
            }
        """
        for mode in ("jit", "aot"):
            with self.subTest(mode=mode):
                result = self._compile_and_run(source, aot=mode == "aot")
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_values_truncate_into_signed_and_unsigned_wide_objects(self):
        source = """
            U64 take_unsigned(U64 value) { return value; }
            I64 return_signed(double value) { return value; }

            int main() {
                double negative = -4294967297.75;
                double maximum = 18446744073709549568.0;
                float below_zero = -0.75f;
                float above_sign = 9223373136366403584.0f;
                I64 signed_value = return_signed(negative);
                U64 unsigned_value = 0ULL;
                U64 *destination = &unsigned_value;
                *destination = maximum;

                if (signed_value != -4294967297LL) return 1;
                if (unsigned_value != 0xfffffffffffff800ULL) return 2;
                if (take_unsigned(above_sign) != 0x8000010000000000ULL) return 3;
                if ((U64)below_zero != 0ULL) return 4;
                if ((I64)-9223372036854775808.0 != (I64)0x8000000000000000ULL) return 5;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_mixed_wide_arithmetic_comparisons_and_conditionals(self):
        source = """
            int calls;
            U64 wide_arm() { calls++; return 0x100000001ULL; }
            double double_arm() { calls++; return 0.5; }

            int main() {
                I64 negative = -4294967297LL;
                U64 positive = 0x100000001ULL;
                if (negative + 0.25 != -4294967296.75) return 1;
                if (0.5 - negative != 4294967297.5) return 2;
                if (positive * 2.0 != 8589934594.0) return 3;
                if (8589934594.0 / positive != 2.0) return 4;
                if (!(negative < 0.0f && 0.0f <= positive && positive == 4294967296.0f))
                    return 5;
                if (!(positive > 0.0 && 0.0 >= negative && 4294967296.0 != positive))
                    return 6;

                int choose_wide = 1;
                double left_wide = choose_wide ? wide_arm() : double_arm();
                double right_wide = choose_wide ? double_arm() : wide_arm();
                choose_wide--;
                double other_left = choose_wide ? wide_arm() : double_arm();
                double other_right = choose_wide ? double_arm() : wide_arm();
                if (left_wide != 4294967297.0 || other_right != 4294967297.0) return 7;
                if (right_wide != 0.5 || other_left != 0.5 || calls != 4) return 8;
                if (sizeof(choose_wide ? positive : 1.0f) != 4) return 9;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_mixed_wide_compound_assignments_convert_after_the_operation(self):
        source = """
            int accesses;
            int index() { accesses++; return 0; }

            int main() {
                I64 signed_value = -4294967297LL;
                signed_value += 1.75;
                if (signed_value != -4294967295LL) return 1;
                signed_value -= 2.5;
                if (signed_value != -4294967297LL) return 2;

                U64 values[1];
                values[0] = 0x8000000000000000ULL;
                values[index()] *= 1.5;
                if (values[0] != 0xc000000000000000ULL || accesses != 1) return 3;
                U64 *address = &values[0];
                *address /= 3.0f;
                if (values[0] != 0x4000000000000000ULL) return 4;

                double total = 8589934594.5;
                I64 operand = 4294967297LL;
                total -= operand;
                float parts[1];
                parts[0] = 3.0f;
                parts[index()] *= 0x100000000ULL;
                if (total != 4294967297.5 || parts[0] != 12884901888.0f || accesses != 2)
                    return 5;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_file_scope_numeric_literals_keep_exact_wide_conversions(self):
        source = """
            float above_halfway = 0x8000008000000001ULL;
            float halfway = 0x8000008000000000ULL;
            static double signed_double = -4294967297LL;
            double one_past_unsigned = 0xffffffffffffffffULL;
            I64 signed_value = -4294967297.75;
            static U64 unsigned_value = 18446744073709549568.0;
            U64 near_zero = -0.75f;

            int main() {
                if (*(U32 *)&above_halfway != 0x5f000001u) return 1;
                if (*(U32 *)&halfway != 0x5f000000u) return 2;
                if (signed_double != -4294967297.0) return 3;
                if (one_past_unsigned != 18446744073709551616.0) return 4;
                if (signed_value != -4294967297LL) return 5;
                if (unsigned_value != 0xfffffffffffff800ULL || near_zero != 0ULL) return 6;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integers_convert_to_simd_lane_widths(self):
        source = """
            int main() {
                U64 above_halfway = 0x8000008000000001ULL;
                I64 negative = -4294967297LL;
                float4 floats = {above_halfway, negative, 0, 1};
                double2 doubles = {negative, above_halfway};
                float4 float_broadcast; float_broadcast = _mm_set1_ps(above_halfway);
                double2 double_broadcast; double_broadcast = _mm_set1_pd(negative);
                if (floats.x != 9223373136366403584.0f) return 1;
                if (float_broadcast.w != 9223373136366403584.0f) return 2;
                if (doubles.x != -4294967297.0) return 3;
                if (double_broadcast.y != -4294967297.0) return 4;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_floating_conversions_reject_invalid_forms_and_recover(self):
        cases = (
            ("U64 outside = -1.0;", "out of range for wide integer initializer"),
            ("U64 outside = 18446744073709551616.0;", "out of range for wide integer initializer"),
            ("I64 outside = 9223372036854775808.0;", "out of range for wide integer initializer"),
            ("I64 outside = 1e400;", "out of range for wide integer initializer"),
            ("int main() { U64 value = 1; value %= 2.0; }", "requires +=, -=, *=, or /="),
            ("int main() { U64 value = (U64)(int *)0; }", "requires an arithmetic scalar operand"),
            ("int main() { I64 value = 1; int *address = (int *)value; }",
             "requires an arithmetic scalar destination"),
        )
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
            root = Path(temporary)
            for source, expected in cases:
                for aot in (False, True):
                    with self.subTest(source=source, aot=aot):
                        failure, _, _ = self._compile(root, source, aot=aot)
                        self.assertEqual(failure.returncode, 2, failure.stdout + failure.stderr)
                        self.assertIn(expected, failure.stderr)

            recovery, _, _ = self._compile_after_failure(
                root, cases[0][0],
                "int main() { U64 value = 4294967299.75; return value != 4294967299ULL; }",
            )
            self.assertEqual(recovery.returncode, 0, recovery.stdout + recovery.stderr)
            result = self._run_i386(root, int(recovery.stdout.strip()))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_halfword_initializers_and_float_assignments_convert(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 u = 65537; I16 s = 65535;
                if (u != 1 || s != -1) return 1;
                u = 65535.75; s = -32768.75;
                if (u != 65535 || s != -32768) return 2;
                unsigned short second = 12345.75;
                short third = -12345.75;
                if (second != 12345 || third != -12345) return 3;
                return 0;
            }
        ''')

    def test_floating_values_convert_in_plain_integer_stores(self):
        source = """
            struct Row { int field; char byte; char sentinel; };
            int calls;
            int index() { calls++; return 1; }
            int *address(int *value) { calls++; return value; }
            int main() {
                int first = 6.75f, second = -11.75;
                static int cached = 42.5;
                char byte = 255.75;
                if (first != 6 || second != -11 || cached != 42 || byte != 255) return 1;
                first = -2147483648.75;
                byte = -0.75f;
                if (first != -2147483647 - 1 || byte != 0) return 2;

                int words[2]; words[0] = 70;
                words[index()] = -12.75;
                *address(&second) = 2147483647.75;
                if (words[0] != 70 || words[1] != -12 || second != 2147483647 || calls != 2)
                    return 3;

                struct Row row; row.sentinel = 71;
                row.field = 218.5f;
                row.byte = 173.9;
                if (row.field != 218 || row.byte != 173 || row.sentinel != 71)
                    return 4;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comma_separated_floating_locals_convert_and_initialize_in_order(self):
        source = """
            int calls;
            double next() { calls++; return calls + 0.25; }
            int main() {
                float first = next(), second = next(), rounded = 16777217.0, zero;
                double wide = 4294967297ULL, sum = first + second, other = next(), empty;
                if (first != 1.25f || second != 2.25f || rounded != 16777216.0f) return 1;
                if (wide != 4294967297.0 || sum != 3.5 || other != 3.25) return 2;
                if (calls != 3 || zero != 0.0f || empty != 0.0) return 3;
                other += 0.5;
                return other == 3.75 && sum == 3.5 ? 0 : 4;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comma_separated_floating_locals_reject_nonscalar_initializers(self):
        for type_name in ("float", "double"):
            source = f"int main() {{ int value; {type_name} first = 1.0, second = &value; return 0; }}"
            for aot in (False, True):
                with self.subTest(type_name=type_name, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(f"{type_name} initializer requires an arithmetic scalar", result.stderr)

    def test_floating_literals_initialize_integer_data_at_the_stored_width(self):
        source = """
            int signed_min = -2147483648.75;
            I16 short_min = -32768.75;
            U32 unsigned_max = 4294967295.75;
            char byte_max = 255.75f;
            U16 near_zero = -0.75;
            int words[3] = {1.75f, -2.5, -3 + 1};
            char bytes[4] = {+254.5, -0.75, 238};
            int tick() {
                static U16 counts[2] = {250.75f, 65535.75};
                if (counts[1] != 65535) return 0;
                return ++counts[0];
            }
            int main() {
                if (signed_min != -2147483647 - 1 || short_min != -32768)
                    return 1;
                if (unsigned_max != 4294967295U || byte_max != 255 || near_zero != 0)
                    return 2;
                if (words[0] != 1 || words[1] != -2 || words[2] != -2)
                    return 3;
                if (bytes[0] != 254 || bytes[1] != 0 || bytes[2] != 238 || bytes[3] != 0)
                    return 4;
                if (tick() != 251 || tick() != 252)
                    return 5;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_plain_floating_integer_stores_reject_const_and_static_overflow(self):
        cases = (
            ("int main() { const int value = 2; value = 1.5; }", "requires a modifiable integer lvalue"),
            ("int main() { const char bytes[1]; bytes[0] = 1.5; }", "requires a modifiable integer lvalue"),
            ("int main() { const int *value; *value = 1.5; }", "requires a modifiable integer lvalue"),
            ("int outside = 2147483648.0;", "out of range for integer initializer"),
            ("I16 outside = -32769.0;", "out of range for integer initializer"),
            ("U32 outside = 4294967296.0;", "out of range for integer initializer"),
            ("char outside[1] = {-1.0};", "out of range for integer initializer"),
            ("char outside = 256.0f;", "out of range for integer initializer"),
        )
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
            root = Path(temporary)
            for source, diagnostic in cases:
                for aot in (False, True):
                    with self.subTest(source=source, aot=aot):
                        result, _, _ = self._compile(root, source, aot=aot)
                        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                        self.assertIn(diagnostic, result.stderr)

    def test_repl_floating_integer_initializer_rolls_back_after_overflow(self):
        with tempfile.TemporaryDirectory(prefix="private-repl-float-integer-") as temporary:
            root = Path(temporary)
            result, _code, data = self._compile_repl_after_struct_failure(root, (
                "I16 words[2] = {-12.75, 31.5f};",
                "char bytes[2] = {42.75, 256.0};",
                "char bytes[2] = {215.9, -0.75};",
                "int main() { return words[0] != -12 || words[1] != 31 || "
                "bytes[0] != 215 || bytes[1] != 0; }",
            ))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(data.stat().st_size, 8)
            runtime = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

    def test_halfword_floating_compounds_compute_before_narrow_store(self):
        self._assert_halfword_runtime('''
            struct Pair { I16 a; U16 b; };
            int main() {
                I16 scalar = 1;
                scalar += -0.75;
                if (scalar != 0) return 1;
                U16 values[2]; values[0] = 3; values[1] = 54321;
                values[0] *= 0.5;
                if (values[0] != 1 || values[1] != 54321) return 2;
                struct Pair p; p.a = -3; p.b = 31;
                p.a /= 2.0;
                if (p.a != -1 || p.b != 31) return 3;
                return 0;
            }
        ''')

    def test_scalar_integer_floating_compounds_use_the_declared_width(self):
        source = """
            struct Row { U32 value; int neighbor; };
            U32 global = 4000000000U;
            int calls;
            int index() { calls++; return 1; }
            U32 *address(U32 *target) { calls++; return target; }
            U32 scale(U32 value) { value /= 2.0f; return value; }

            int main() {
                unsigned int word = 4U;
                word *= 1.5f;
                if (word != 6 || scale(2147483904U) != 1073741952U) return 1;

                global -= 0.25;
                if (global != 3999999999U) return 2;
                U32 values[2]; values[0] = 4; values[1] = 2147483712U;
                values[index()] /= 2.0;
                *address(&values[0]) *= 1.5;
                if (values[0] != 6 || values[1] != 1073741856U || calls != 2) return 3;

                struct Row row; row.value = 2147483648U; row.neighbor = 73;
                row.value -= 0.5;
                if (row.value != 2147483647U || row.neighbor != 73) return 4;
                int signed_word = -7; signed_word += 1.5;
                char byte = 63; byte *= 0.5;
                if (signed_word != -5 || byte != 31) return 5;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_scalar_integer_floating_compounds_reject_invalid_operators_and_const(self):
        cases = (
            ("U32 value = 4; value %= 1.5;", "requires +=, -=, *=, or /="),
            ("U32 value = 4; U32 *p = &value; *p &= 1.5;", "requires +=, -=, *=, or /="),
            ("int value = 4; value <<= 1.5;", "requires +=, -=, *=, or /="),
            ("const U32 value = 4; value *= 1.5;", "requires a modifiable integer lvalue"),
            ("const U32 values[1]; values[0] *= 1.5;",
             "requires a modifiable integer lvalue"),
            ("const U32 *value; *value *= 1.5;", "requires a modifiable integer lvalue"),
        )
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temporary:
            root = Path(temporary)
            for body, diagnostic in cases:
                for aot in (False, True):
                    with self.subTest(body=body, aot=aot):
                        result, _, _ = self._compile(root, f"int main() {{ {body} }}", aot=aot)
                        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                        self.assertIn(diagnostic, result.stderr)

    def test_two_double_parameters_keep_their_full_cdecl_width(self):
        result = self._compile_and_run(
            """
            double combine(double first, double second) {
              return first * 10.0 + second;
            }

            int main() {
              return (int)combine(3.0, 4.0);
            }
            """
        )
        self.assertEqual(result.returncode, 34, result.stdout + result.stderr)

    def test_double_then_integer_arguments_use_cdecl_source_order(self):
        result = self._compile_and_run(
            """
            double combine(double first, int second) {
              return first * 10.0 + (double)second;
            }

            int main() {
              return (int)combine(3.0, 4);
            }
            """
        )
        self.assertEqual(result.returncode, 34, result.stdout + result.stderr)

    def test_pointer_to_floating_parameter_is_rejected(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-pointer-float-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, _data = self._compile(
                Path(temporary),
                """
                void consume_float(float value) {
                }

                int main() {
                  int value = 0;
                  consume_float(&value);
                  return 0;
                }
                """,
            )
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn(
            "cdecl argument type does not match fixed parameter",
            result.stderr,
        )

    def test_method_expressions_and_statements_convert_integer_zero_to_double(self):
        result = self._compile_and_run(
            """
            int recorded_kind;
            double recorded_number;
            int recorded_offset;
            int recorded_length;

            class Probe {
              int Inspect(int kind, double number, int offset, int length) {
                if (kind != 17) return 1;
                if (number != 0.0) return 2;
                if (offset != -31) return 3;
                if (length != 37) return 4;
                return 0;
              }

              void Record(int kind, double number,
                          int offset, int length) {
                recorded_kind = kind;
                recorded_number = number;
                recorded_offset = offset;
                recorded_length = length;
              }
            };

            int main() {
              Probe probe;
              int expression_status = probe.Inspect(17, 0, -31, 37);
              if (expression_status != 0) return expression_status;
              probe.Record(23, 0, -41, 47);
              if (recorded_kind != 23) return 5;
              if (recorded_number != 0.0) return 6;
              if (recorded_offset != -41) return 7;
              if (recorded_length != 47) return 8;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_variadic_float_tail_widens_and_cleans_its_double_slot(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-variadic-float-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, code_path, _data = self._compile(
                Path(temporary),
                """
                void consume(int marker, ...) {
                }

                int main() {
                  float fraction = 2.5f;
                  consume(7, fraction, 13);
                  return 0;
                }
                """,
            )
            self.assertEqual(
                result.returncode,
                0,
                result.stdout + result.stderr,
            )
            entry_offset = int(result.stdout.strip())
            main_code = code_path.read_bytes()[entry_offset:]

        self.assertIn(
            b"\xf3\x0f\x5a\xc0",
            main_code,
            "expected CVTSS2SD for the variadic float argument",
        )
        cleanup_sites = [
            offset
            for offset in range(len(main_code) - 7)
            if main_code[offset] == 0xE8
            and main_code[offset + 5 : offset + 8] == b"\x83\xc4\x10"
        ]
        self.assertEqual(
            len(cleanup_sites),
            1,
            "expected one variadic call followed by ADD ESP, 16",
        )

    def test_browser_token_call_converts_integer_zero_to_double(self):
        result = self._compile_and_run(
            """
            int seen_kind;
            double seen_number;
            int seen_offset;
            int seen_length;
            int seen_line;

            void emit_number_token(int kind, double number,
                                   int string_offset, int string_length,
                                   int line) {
              seen_kind = kind;
              seen_number = number;
              seen_offset = string_offset;
              seen_length = string_length;
              seen_line = line;
            }

            int main() {
              emit_number_token(17, 0, -31, 37, 43);
              if (seen_kind != 17) return 1;
              if (seen_number != 0.0) return 2;
              if (seen_offset != -31) return 3;
              if (seen_length != 37) return 4;
              if (seen_line != 43) return 5;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsigned_values_convert_exactly_to_float_and_double(self):
        result = self._compile_and_run(
            """
            double global_maximum_double = 0xffffffffu;
            float global_high_float = 0x80000000u;

            double take_double(double value) { return value; }
            float take_float(float value) { return value; }
            uint32_t return_maximum() { return 0xffffffffu; }

            int main() {
              uint32_t zero = 0u;
              uint32_t below_sign = 0x7fffffffu;
              uint32_t high_bit = 0x80000000u;
              uint32_t maximum = return_maximum();
              double zero_double = (double)zero;
              double below_double = below_sign;
              double high_double = (double)high_bit;
              double maximum_double = take_double(maximum);
              float high_float = (float)high_bit;
              float maximum_float = take_float(maximum);

              if (zero_double != 0.0) return 1;
              if (below_double != 2147483647.0) return 2;
              if (high_double != 2147483648.0) return 3;
              if (maximum_double != 4294967295.0) return 4;
              if (high_float != 2147483648.0f) return 5;
              if (maximum_float != 4294967296.0f) return 6;
              if (maximum + 0.25 != 4294967295.25) return 7;
              if (0.25 + maximum != 4294967295.25) return 8;
              if ((double)(maximum & 0x80000000u) != 2147483648.0)
                return 9;
              if ((double)(high_bit >> 1u) != 1073741824.0) return 10;
              if ((double)-3 != -3.0) return 11;
              if (global_maximum_double != 4294967295.0) return 12;
              if (global_high_float != 2147483648.0f) return 13;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_remainder_assignment_reports_and_recovers(self):
        failing_source = """
            int main() {
              float value = 5.0f;
              value %= 2;
              return 0;
            }
        """
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-remainder-assignment-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            root = Path(temporary)
            failure, _code_path, _data_path = self._compile(
                root, failing_source
            )
            self.assertEqual(
                failure.returncode,
                2,
                failure.stdout + failure.stderr,
            )
            self.assertIn(
                "remainder compound assignment requires an integer lvalue",
                failure.stderr,
            )

            recovery, _code_path, _data_path = self._compile_after_failure(
                root,
                failing_source,
                """
                int main() {
                  uint32_t value = 0xffffffffu;
                  value %= 10u;
                  return value == 5u ? 0 : 1;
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

    def test_unsigned_function_and_method_returns_convert_to_float_lanes(self):
        result = self._compile_and_run(
            """
            double maximum_as_double() { return 0xffffffffu; }
            float high_as_float() { return 0x80000000u; }

            class Converter {
              double Maximum() { return 0xffffffffu; }
              float High() { return 0x80000000u; }
            };

            int main() {
              Converter converter;
              Converter *pointer = &converter;
              if (maximum_as_double() != 4294967295.0) return 1;
              if (high_as_float() != 2147483648.0f) return 2;
              if (converter.Maximum() != 4294967295.0) return 3;
              if (pointer->High() != 2147483648.0f) return 4;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_values_convert_to_unsigned_words_across_runtime_forms(self):
        result = self._compile_and_run(
            """
            uint32_t global_from_float = 4294967040.0f;
            uint32_t global_from_double = 4294967295.9999995;

            uint32_t take_unsigned(uint32_t value) { return value; }
            uint32_t return_unsigned() { return 2147483648.75; }
            uint32_t block_static_unsigned() {
              static uint32_t value = 4294967295.75;
              return value;
            }

            struct Box { uint32_t value; };

            int main() {
              uint32_t cast_negative = (uint32_t)-0.9999999999999999;
              uint32_t cast_low = (uint32_t)2147483647.9999998;
              uint32_t initialized_high = 2147483648.75;
              uint32_t assigned_maximum;
              uint32_t pointed_value = 1u;
              uint32_t *pointer = &pointed_value;
              uint32_t values[3];
              struct Box box;

              assigned_maximum = 4294967295.9999995;
              *pointer = -0.75f;
              values[0] = 0.99999994f;
              values[1] = 2147483904.0f;
              values[2] = 4294967040.0f;
              box.value = 2147483649.75;

              if (cast_negative != 0u) return 1;
              if (cast_low != 0x7fffffffu) return 2;
              if (initialized_high != 0x80000000u) return 3;
              if (assigned_maximum != 0xffffffffu) return 4;
              if (pointed_value != 0u) return 5;
              if (values[0] != 0u) return 6;
              if (values[1] != 0x80000100u) return 7;
              if (values[2] != 0xffffff00u) return 8;
              if (box.value != 0x80000001u) return 9;
              if (take_unsigned(4294967295.75) != 0xffffffffu) return 10;
              if (return_unsigned() != 0x80000000u) return 11;
              if (block_static_unsigned() != 0xffffffffu) return 12;
              if (global_from_float != 0xffffff00u) return 13;
              if (global_from_double != 0xffffffffu) return 14;
              if ((uint32_t)-0.0 != 0u) return 15;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_unsupported_floating_to_word_forms_report_and_recover(self):
        cases = (
            (
                "compound shift",
                "int main() { uint32_t value = 3u; value >>= 0.5; return 0; }",
                "integer floating compound requires +=, -=, *=, or /=",
            ),
            (
                "pointer target",
                "int main() { uint32_t *value = (uint32_t *)1.5; return 0; }",
                "floating to pointer conversion is not supported",
            ),
            (
                "vector source",
                "int main() { double2 value; return (uint32_t)value; }",
                "conversion to unsigned requires a scalar word or floating value",
            ),
        )
        for name, source, diagnostic in cases:
            with self.subTest(name=name), tempfile.TemporaryDirectory(
                prefix="private-cupidc-float-to-word-form-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code_path, _data_path = self._compile(
                    Path(temporary), source
                )
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn(diagnostic, result.stderr)

        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-float-to-unsigned-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            root = Path(temporary)
            recovery, _code_path, _data_path = self._compile_after_failure(
                root,
                cases[0][1],
                """
                int main() {
                  uint32_t maximum = 4294967295.9999995;
                  return maximum == 0xffffffffu ? 0 : 1;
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

    def test_character_values_cast_to_both_floating_widths(self):
        result = self._compile_and_run(
            """
            int main() {
              char *digits = "79";
              char seven = digits[0];
              float as_float = (float)seven;
              double as_double = (double)seven;
              float arithmetic_float =
                  (float)(digits[1] - digits[0]);
              double arithmetic_double =
                  (double)(digits[1] - digits[0]);
              if (as_float != 55.0f) return 1;
              if (as_double != 55.0) return 2;
              if (arithmetic_float != 2.0f) return 3;
              if (arithmetic_double != 2.0) return 4;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_character_assignment_reaches_scalar_and_array_fp_targets(self):
        result = self._compile_and_run(
            """
            float scalar_float;
            double scalar_double;
            float float_values[1];
            double double_values[1];

            int main() {
              char code = 'A';
              scalar_float = code;
              scalar_double = code;
              float_values[0] = code;
              double_values[0] = code;
              if (scalar_float != 65.0f) return 1;
              if (scalar_double != 65.0) return 2;
              if (float_values[0] != 65.0f) return 3;
              if (double_values[0] != 65.0) return 4;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_global_fixed_float_and_double_arrays_keep_width_and_stride(self):
        result = self._compile_and_run(
            """
            float singles[3];
            double doubles[3];

            int main() {
              singles[0] = 1;
              singles[1] = 2.25;
              doubles[0] = singles[1];
              singles[2] = doubles[0];
              doubles[1] = 100.5;
              doubles[2] = doubles[0] + doubles[1];
              if (singles[0] != 1.0) return 1;
              if (singles[1] != 2.25) return 2;
              if (singles[2] != 2.25) return 3;
              if (doubles[0] != 2.25) return 4;
              if (doubles[1] != 100.5) return 5;
              if (doubles[2] != 102.75) return 6;
              if (sizeof(*singles) != 4) return 7;
              if (sizeof(*doubles) != 8) return 8;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_global_floating_literals_keep_adjacent_double_storage_independent(self):
        result = self._compile_and_run(
            """
            float leading_float = 1.25f;
            double first_double = 12.5;
            double second_double = -3.25;
            float trailing_float = -4.5f;
            int sentinel = 73;

            int main() {
              if (leading_float != 1.25f) return 1;
              if (first_double != 12.5) return 2;
              if (second_double != -3.25) return 3;
              if (trailing_float != -4.5f) return 4;
              if (sentinel != 73) return 5;
              first_double = 9.5;
              if (second_double != -3.25) return 6;
              second_double = 7.75;
              if (first_double != 9.5) return 7;
              if (leading_float != 1.25f) return 8;
              if (trailing_float != -4.5f) return 9;
              if (sentinel != 73) return 10;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_decimal_literal_uses_the_nearest_binary64_payload(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-decimal-payload-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, data_path = self._compile(
                Path(temporary),
                """
                double value = 0.75;
                """,
            )
            self.assertEqual(
                result.returncode,
                0,
                result.stdout + result.stderr,
            )
            payload = data_path.read_bytes()[:8]

        self.assertEqual(payload, bytes.fromhex("000000000000e83f"))

    def test_equivalent_exponent_literal_keeps_the_exact_binary64_payload(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-exponent-payload-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, data_path = self._compile(
                Path(temporary),
                """
                double value = 75e-2;
                """,
            )
            self.assertEqual(
                result.returncode,
                0,
                result.stdout + result.stderr,
            )
            payload = data_path.read_bytes()[:8]

        self.assertEqual(payload, bytes.fromhex("000000000000e83f"))

    def test_long_decimal_significands_resolve_binary64_halfway_cases(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-long-decimal-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, data_path = self._compile(
                Path(temporary),
                """
                double halfway =
                    1.00000000000000011102230246251565404236316680908203125;
                double above_halfway =
                    1.00000000000000011102230246251565404236316680908203126;
                """,
            )
            self.assertEqual(
                result.returncode,
                0,
                result.stdout + result.stderr,
            )
            payload = data_path.read_bytes()[:16]

        self.assertEqual(
            payload,
            bytes.fromhex(
                "000000000000f03f"
                "010000000000f03f"
            ),
        )

    def test_local_and_static_fixed_floating_arrays_execute(self):
        result = self._compile_and_run(
            """
            int main() {
              float local_singles[2];
              double local_doubles[2];
              static float saved_singles[2];
              static double saved_doubles[2];
              local_singles[0] = 1.5;
              local_singles[1] = 2.5;
              local_doubles[0] = local_singles[0] + local_singles[1];
              local_doubles[1] = 8;
              saved_singles[1] = local_doubles[0];
              saved_doubles[1] = local_doubles[1] + saved_singles[1];
              if (local_doubles[0] != 4.0) return 1;
              if (saved_singles[1] != 4.0) return 2;
              if (saved_doubles[1] != 12.0) return 3;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_array_arithmetic_compound_assignments_execute(self):
        result = self._compile_and_run(
            """
            float singles[1];
            double doubles[1];

            int main() {
              singles[0] = 5.0;
              singles[0] += 3.0;
              singles[0] *= 2.0;
              singles[0] -= 4.0;
              singles[0] /= 3.0;
              doubles[0] = 20.0;
              doubles[0] += 2.0;
              doubles[0] *= 3.0;
              doubles[0] -= 6.0;
              doubles[0] /= 4.0;
              if (singles[0] != 4.0) return 1;
              if (doubles[0] != 15.0) return 2;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_pointers_keep_typed_indirect_lvalues(self):
        result = self._compile_and_run(
            """
            float singles[3];
            double doubles[3];
            float addressed_float;
            double addressed_double;
            int index_calls;
            int pointer_calls;

            int next_index() {
              index_calls += 1;
              return 1;
            }

            double *next_double_pointer() {
              pointer_calls += 1;
              return doubles;
            }

            void update(float *single_pointer, double *double_pointer) {
              *single_pointer = -0.0f;
              single_pointer[next_index()] = 3.0f;
              single_pointer[1] += 5.0;
              single_pointer[1] -= 2.0f;
              single_pointer[1] *= 4;
              single_pointer[1] /= 3.0;
              *double_pointer = 6.0;
              *double_pointer += 2.0f;
              *double_pointer -= 1;
              *double_pointer *= 3.0;
              *double_pointer /= 7.0;
              *next_double_pointer() += 4.0;
            }

            int main() {
              float *single_pointer = singles;
              double *double_pointer = doubles;
              float *addressed_float_pointer = &addressed_float;
              double *addressed_double_pointer = &addressed_double;
              update(single_pointer, double_pointer);
              *addressed_float_pointer = 2.75f;
              *addressed_double_pointer = 8.25;
              if (index_calls != 1) return 1;
              if (pointer_calls != 1) return 2;
              if (single_pointer[1] != 8.0f) return 3;
              if (double_pointer[0] != 7.0) return 4;
              if (sizeof(*single_pointer) != 4) return 5;
              if (sizeof(*double_pointer) != 8) return 6;
              if (*(int *)single_pointer != (-2147483647 - 1)) return 7;
              if (next_double_pointer()[0] != 7.0) return 8;
              if (pointer_calls != 2) return 9;
              if ((&addressed_float)[0] != 2.75f) return 10;
              if ((&addressed_double)[0] != 8.25) return 11;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_deeper_floating_pointers_have_a_useful_diagnostic(self):
        for declaration in ("float **values;", "double **values;"):
            with self.subTest(declaration=declaration), tempfile.TemporaryDirectory(
                prefix="private-cupidc-deep-floating-pointer-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code, _data = self._compile(
                    Path(temporary), declaration
                )
            self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
            self.assertIn(
                "floating pointer depth greater than one is not supported",
                result.stderr,
            )

    def test_indirect_floating_updates_preserve_results_and_evaluate_once(self):
        result = self._compile_and_run(
            """
            float pointed_float = -0.0f;
            double pointed_double = 8.5;
            int pointer_calls;

            float *next_float_pointer() {
              pointer_calls += 1;
              return &pointed_float;
            }

            double *next_double_pointer() {
              pointer_calls += 1;
              return &pointed_double;
            }

            int main() {
              float old_float = (*next_float_pointer())++;
              double new_double = --*next_double_pointer();

              if (pointer_calls != 2) return 1;
              if (*(int *)&old_float != (int)0x80000000) return 2;
              if (pointed_float != 1.0f) return 3;
              if (new_double != 7.5) return 4;
              if (pointed_double != 7.5) return 5;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_indexed_floating_updates_keep_the_selected_element(self):
        result = self._compile_and_run(
            """
            float singles[2];
            double doubles[2];
            int index_calls;

            int next_index() {
              int result = index_calls;
              index_calls += 1;
              return result;
            }

            int main() {
              singles[0] = 2.25f;
              doubles[1] = 4.5;

              float new_single = ++singles[next_index()];
              double old_double = doubles[next_index()]--;

              if (index_calls != 2) return 1;
              if (new_single != 3.25f || singles[0] != 3.25f) return 2;
              if (old_double != 4.5 || doubles[1] != 3.5) return 3;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_member_floating_updates_keep_the_selected_storage(self):
        result = self._compile_and_run(
            """
            struct Sample {
              float single;
              double wide;
              float taps[2];
              double nan_value;
            };

            struct Sample sample;
            int record_calls;
            int index_calls;

            struct Sample *next_sample() {
              record_calls += 1;
              return &sample;
            }

            int next_index() {
              index_calls += 1;
              return 1;
            }

            int main() {
              int nan_words[2];
              int *old_nan_words;
              sample.single = 1.5f;
              sample.wide = 4.25;
              sample.taps[1] = -0.0f;
              nan_words[0] = 0x12345678;
              nan_words[1] = 0x7ff81234;
              sample.nan_value = *(double *)nan_words;

              float new_single = ++next_sample()->single;
              double old_wide = sample.wide--;
              float old_tap = sample.taps[next_index()]++;
              double old_nan = sample.nan_value++;
              old_nan_words = (int *)&old_nan;

              if (record_calls != 1 || index_calls != 1) return 1;
              if (new_single != 2.5f || sample.single != 2.5f) return 2;
              if (old_wide != 4.25 || sample.wide != 3.25) return 3;
              if (*(int *)&old_tap != (int)0x80000000) return 4;
              if (sample.taps[1] != 1.0f) return 5;
              if (old_nan_words[0] != 0x12345678 ||
                  old_nan_words[1] != 0x7ff81234) return 6;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_derived_floating_update_statements_use_the_same_lvalue_path(self):
        result = self._compile_and_run(
            """
            struct Sample { double value; };

            float values[1];
            struct Sample sample;
            int index_calls;
            int initializer_calls;

            int next_index() {
              index_calls += 1;
              return 0;
            }

            int begin_loop() {
              initializer_calls += 1;
              return 0;
            }

            int main() {
              int loop_count = 0;
              values[0] = 1.25f;
              sample.value = 6.5;
              values[next_index()]++;
              --values[0];
              values[0]--;
              ++values[0];
              sample.value--;
              ++sample.value;
              sample.value++;
              --sample.value;
              for (begin_loop(); loop_count < 2; values[0]++)
                loop_count += 1;
              if (initializer_calls != 1 || index_calls != 1 ||
                  values[0] != 3.25f) return 1;
              return sample.value == 6.5 ? 0 : 2;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_grouped_direct_floating_updates_keep_lvalue_identity(self):
        result = self._compile_and_run(
            """
            int main() {
              float single = 2.5f;
              double wide = 6.5;
              float old_single = (single)++;
              double old_wide = ((wide))--;
              float new_single = ++(single);
              double new_wide = --((wide));

              if (old_single != 2.5f || single != 4.5f) return 1;
              if (old_wide != 6.5 || wide != 4.5) return 2;
              if (new_single != 4.5f || new_wide != 4.5) return 3;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_lvalue_failure_allows_same_process_recovery(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-floating-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            root = Path(temporary)
            compile_result, _code, _data = self._compile_after_failure(
                root,
                "float **unsupported_pointer;",
                """
                double values[2];

                int main() {
                  double *pointer = values;
                  pointer[1] = 3.5;
                  *pointer = 1.25;
                  return pointer[1] == 3.5 && *pointer == 1.25 ? 0 : 1;
                }
                """,
            )
            self.assertEqual(
                compile_result.returncode,
                0,
                compile_result.stdout + compile_result.stderr,
            )
            entry_offset = int(compile_result.stdout.strip())
            run_result = self._run_i386(root, entry_offset)
        self.assertEqual(
            run_result.returncode,
            0,
            run_result.stdout + run_result.stderr,
        )

    def test_typed_floating_pointers_keep_direct_update_results(self):
        result = self._compile_and_run(
            """
            struct Pair {
              int first;
              int second;
            };

            int main() {
              char char_values[2];
              int int_values[2];
              float single_values[2];
              double double_values[2];
              struct Pair pair_values[2];
              char *char_pointer = char_values;
              int *int_pointer = int_values;
              float *single_pointer = single_values;
              double *double_pointer = double_values;
              struct Pair *pair_pointer = pair_values;
              char_values[1] = 5;
              int_values[1] = 7;
              single_values[0] = 1.0f;
              single_values[1] = 2.0f;
              double_values[0] = 3.0;
              double_values[1] = 4.0;
              pair_values[1].second = 11;
              char *old_char = char_pointer++;
              int *old_int = int_pointer++;
              float *old_single = single_pointer++;
              double *old_double = double_pointer++;
              struct Pair *old_pair = pair_pointer++;

              if (old_char != char_values) return 1;
              if (old_int != int_values) return 2;
              if (old_single != single_values) return 3;
              if (old_double != double_values) return 4;
              if (old_pair != pair_values) return 5;
              if (*char_pointer != 5) return 6;
              if (*int_pointer != 7) return 7;
              if (*single_pointer != 2.0f) return 8;
              if (*double_pointer != 4.0) return 9;
              if (pair_pointer->second != 11) return 10;
              if (--char_pointer != char_values) return 11;
              if (--int_pointer != int_values) return 12;
              if (--single_pointer != single_values) return 13;
              if (--double_pointer != double_values) return 14;
              if (--pair_pointer != pair_values) return 15;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_array_parameters_decay_to_typed_pointers(self):
        result = self._compile_and_run(
            """
            int check_function(float singles[], double doubles[]) {
              singles[1] = 3.25f;
              doubles[1] = 7.5;
              return singles[1] == 3.25f && doubles[1] == 7.5 ? 0 : 1;
            }

            class Probe {
              int Check(float singles[], double doubles[]) {
                singles[0] = 1.5f;
                doubles[0] = 9.25;
                return singles[0] == 1.5f && doubles[0] == 9.25 ? 0 : 2;
              }
            };

            int main() {
              float singles[2];
              double doubles[2];
              Probe probe;
              int function_status = check_function(singles, doubles);
              int method_status = probe.Check(singles, doubles);
              if (function_status != 0) return function_status;
              if (method_status != 0) return method_status;
              if (singles[1] != 3.25f || doubles[1] != 7.5) return 3;
              if (singles[0] != 1.5f || doubles[0] != 9.25) return 4;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_string_subscript_drops_stale_floating_array_metadata(self):
        result = self._compile_and_run(
            """
            double floating_values[1];

            int main() {
              floating_values[0] = 2.5;
              floating_values;
              if ("AZ"[1] != 'Z') return 1;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_global_floating_matrices_keep_row_and_scalar_widths(self):
        result = self._compile_and_run(
            """
            int leading_canary = 17;
            float singles[2][3];
            double doubles[2][2];
            int trailing_canary = 29;

            int main() {
              singles[0][0] = 1.25f;
              singles[1][2] = -3.5f;
              doubles[0][1] = 12.5;
              doubles[1][0] = singles[1][2];
              if (singles[0][0] != 1.25f) return 1;
              if (singles[1][2] != -3.5f) return 2;
              if (doubles[0][1] != 12.5) return 3;
              if (doubles[1][0] != -3.5) return 4;
              if (sizeof(*singles) != 12) return 5;
              if (sizeof(**singles) != 4) return 6;
              if (sizeof(*doubles) != 16) return 7;
              if (sizeof(**doubles) != 8) return 8;
              if (leading_canary != 17) return 9;
              if (trailing_canary != 29) return 10;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_matrices_cover_local_static_and_three_dimensional_storage(self):
        result = self._compile_and_run(
            """
            float global_cube[2][2][2];
            int global_canary = 31;

            int main() {
              int leading_canary = 37;
              float local_matrix[2][3];
              double local_cube[2][2][2];
              int trailing_canary = 41;
              static double saved_matrix[2][2];
              static float saved_cube[2][2][2];

              global_cube[1][0][1] = 2.5f;
              global_cube[1][0][1] *= 2;
              local_matrix[1][2] = 7.25f;
              local_cube[0][1][1] = 9.5;
              saved_matrix[1][0] = local_matrix[1][2];
              saved_cube[1][1][0] = local_cube[0][1][1];
              saved_cube[1][1][0] += 0.5f;

              if (global_cube[1][0][1] != 5.0f) return 1;
              if (local_matrix[1][2] != 7.25f) return 2;
              if (local_cube[0][1][1] != 9.5) return 3;
              if (saved_matrix[1][0] != 7.25) return 4;
              if (saved_cube[1][1][0] != 10.0f) return 5;
              if (sizeof(*global_cube) != 16) return 6;
              if (sizeof(**global_cube) != 8) return 7;
              if (sizeof(***global_cube) != 4) return 8;
              if (sizeof(*local_cube) != 32) return 9;
              if (sizeof(**local_cube) != 16) return 10;
              if (sizeof(***local_cube) != 8) return 11;
              if (leading_canary != 37) return 12;
              if (trailing_canary != 41) return 13;
              if (global_canary != 31) return 14;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_repl_floating_matrices_remain_typed_across_lines(self):
        result = self._compile_repl_and_run(
            (
                "double repl_matrix[2][3];",
                "float repl_cube[2][2][2];",
                "int repl_canary = 43;",
                """
                int probe() {
                  repl_matrix[1][2] = 6.5;
                  repl_matrix[1][2] += 1.0f;
                  repl_cube[1][0][1] = 4.25f;
                  if (repl_matrix[1][2] != 7.5) return 1;
                  if (repl_cube[1][0][1] != 4.25f) return 2;
                  if (sizeof(*repl_matrix) != 24) return 3;
                  if (sizeof(**repl_matrix) != 8) return 4;
                  if (sizeof(*repl_cube) != 16) return 5;
                  if (sizeof(**repl_cube) != 8) return 6;
                  if (sizeof(***repl_cube) != 4) return 7;
                  if (repl_canary != 43) return 8;
                  return 0;
                }
                """,
                "probe;",
            )
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_floating_array_bitwise_compound_has_a_useful_diagnostic(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-float-array-compound-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, _data = self._compile(
                Path(temporary),
                """
                float values[1];

                int main() {
                  values[0] &= 1;
                  return 0;
                }
                """,
            )
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
        self.assertIn(
            "bitwise/shift compound assignment not valid on FP arrays",
            result.stderr,
        )

    def test_floating_record_fields_keep_scalar_and_array_storage_typed(self):
        result = self._compile_and_run(
            """
            struct Sample {
              int leading;
              float reading;
              double values[2];
              float *reading_pointer;
              int trailing;
            };

            class Meter {
              int leading;
              double reading;
              float values[2];
              double *reading_pointer;
              int trailing;
            };

            struct Sample samples[2];
            Meter meter;
            int index_calls;

            int next_index() {
              index_calls += 1;
              return 1;
            }

            int main() {
              float pointer_singles[2];
              double pointer_doubles[2];
              struct Sample *sample_pointer = samples;
              Meter *meter_pointer = &meter;
              pointer_singles[1] = 6.25f;
              pointer_doubles[1] = 12.5;
              samples[0].leading = 11;
              samples[0].reading = -0.0f;
              samples[0].values[0] = 2.0;
              samples[0].trailing = 13;
              samples[next_index()].reading = 3.0f;
              samples[1].reading += 5.0;
              samples[1].reading -= 2;
              samples[1].reading *= 4.0f;
              samples[1].reading /= 3.0;
              samples[1].values[1] = 9.0;
              samples[1].values[1] += 3.0f;
              sample_pointer->values[1] = 7.5;
              sample_pointer->values[1] *= 2;
              sample_pointer->reading_pointer = pointer_singles;

              meter.leading = 17;
              meter.reading = 20.0;
              meter_pointer->reading /= 4.0f;
              meter.values[0] = 1.5f;
              meter_pointer->values[0] += 2;
              meter_pointer->reading_pointer = pointer_doubles;
              meter.trailing = 19;

              if (index_calls != 1) return 1;
              if (samples[1].reading != 8.0f) return 2;
              if (samples[1].values[1] != 12.0) return 3;
              if (sample_pointer->values[1] != 15.0) return 4;
              if ((1.0f / samples[0].reading) >= 0.0f) return 5;
              if (samples[0].leading != 11) return 6;
              if (samples[0].trailing != 13) return 7;
              if (meter.reading != 5.0) return 8;
              if (meter.values[0] != 3.5f) return 9;
              if (meter.leading != 17) return 10;
              if (meter.trailing != 19) return 11;
              if (sample_pointer->reading_pointer[1] != 6.25f) return 12;
              if (meter_pointer->reading_pointer[1] != 12.5) return 13;
              if (sizeof(samples[next_index()].values[1]) != 8) return 14;
              if (sizeof(meter.values[0]) != 4) return 15;
              if (index_calls != 1) return 16;
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
