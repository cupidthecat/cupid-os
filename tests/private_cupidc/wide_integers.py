## @file wide_integers.py
#  @brief Check 64-bit constants, arithmetic, switches and i386 calls.

import tempfile
from pathlib import Path


class WideIntegerCases:
    def test_wide_constant_array_bounds_reduce_before_object_size_checks(self):
        source = """
            int values[0x100000001ULL - 0x100000000ULL];
            typedef int Row[(0x1ffffffffULL - 0xffffffffu) / (1ULL << 31)];

            int main() {
                Row row;
                int matrix[(-4294967296LL + 0xffffffffu) + 3][~0ULL >> 63];
                int cast_bound[(U32)0x100000003ULL];
                if (sizeof(values) != 4 || sizeof(row) != 8 || sizeof(matrix) != 8)
                    return 1;
                return sizeof(cast_bound) != 12;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_switch_compares_both_words_and_preserves_fallthrough(self):
        source = """
            int calls;
            U64 select(U64 value) { calls++; return value; }

            int dispatch(U64 value) {
                int score = 0;
                switch (select(value)) {
                    default: score += 1;
                    case 1: score += 2; break;
                    case (1ULL << 32) + 1:
                    case 0x200000001ULL: score += 4;
                    case -1: score += 8; break;
                    if (0) {
                        case 0x300000001ULL:
                        case 6: case 7: case 8: case 9: score += 16;
                    }
                }
                return score;
            }

            int main() {
                if (dispatch(1) != 2 || dispatch(0) != 3) return 1;
                if (dispatch(0x100000001ULL) != 12) return 2;
                if (dispatch(0x200000001ULL) != 12) return 3;
                if (dispatch(0xffffffffffffffffULL) != 8) return 4;
                if (dispatch(0x300000001ULL) != 16 || calls != 6) return 5;

                int count = 0;
                for (int i = 0; i < 5000; i++) {
                    switch (-4294967297LL) {
                        case -4294967297LL:
                            switch (0x200000001ULL) {
                                case 0x200000001ULL: count++; continue;
                            }
                        default: return 6;
                    }
                }
                return count != 5000;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_constant_initializers_preserve_types_and_target_bytes(self):
        source = """
            enum Numbers { Base = 1ULL << 32, Next, Signed = -4294967297LL };
            U64 values[3] = { Next, 1 ? Base + 2 : 1ULL / 0 };
            I64 scaled = Signed * 2;
            float rounded = Base + 3;
            double exact = Signed - 2;

            int main() {
                static U64 persistent[2] = { (Base | 0xa0u), Next * 2 };
                if (sizeof(Next) != 8 || Next != 0x100000001ULL) return 1;
                if (values[0] != Next || values[1] != 0x100000002ULL || values[2] != 0) return 2;
                if (scaled != -8589934594LL || rounded != 4294967296.0f || exact != -4294967299.0)
                    return 3;
                if (persistent[0] != 0x1000000a0ULL || persistent[1] != 0x200000002ULL) return 4;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_repl_retains_wide_enumerators_and_array_values_across_units(self):
        result = self._compile_repl_and_run((
            "enum Large { High = 0x8000000000000000ULL, Following };",
            "typedef U64 Row[2];",
            "Row values = { Following, High + 7 };",
            "U64 computed = (High >> 63) && 1 ? Following - High : 0;",
            """int main() {
                return values[0] != 0x8000000000000001ULL ||
                       values[1] != 0x8000000000000007ULL || computed != 1ULL;
            }""",
        ))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_constants_reject_overflow_and_invalid_switch_labels(self):
        failures = (
            ("int a[0x100000001ULL];", "does not fit a word"),
            ("I64 x = 9223372036854775807LL + 1;", "overflow"),
            ("I64 x = (-9223372036854775807LL-1) / -1;", "overflow"),
            ("I64 x = (-9223372036854775807LL-1) * -2;", "overflow"),
            ("U64 x = 1ULL << 64;", "shift count is out of range"),
            ("U64 x = 1ULL >> -1;", "shift count is out of range"),
            ("U64 x = (int *)1;", "cast requires an integer type"),
            ("U64 x[1] = {1ULL % 0};", "division by zero"),
            ("enum E { Max = 9223372036854775807LL, Overflow };", "enum value overflow"),
            ("int f(U32 x) { switch (x) { case 1: case 0x100000001ULL: return 1; }}",
             "duplicate switch case value"),
            ("int f(U64 x) { switch (x) { case -1: case ~0ULL: return 1; }}",
             "duplicate switch case value"),
            ("int f(U64 x) { switch (x) { default: default: return 1; }}",
             "duplicate default label"),
            ("int f(double value) { switch (value) { case 0: return 1; }}",
             "selector requires an integer"),
        )
        for source, diagnostic in failures:
            for aot in (False, True):
                with self.subTest(source=source, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    root = Path(temporary)
                    result, code, data = self._compile(root, source, aot=aot)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertIn(diagnostic, result.stderr)
                    self.assertFalse(code.exists())
                    self.assertFalse(data.exists())

        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            result, _, _ = self._compile_after_failure(
                root, failures[-2][0],
                "int main() { switch (1ULL << 32) { case 0x100000000ULL: return 0; } return 1; }",
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            runtime = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

    def test_wide_integer_objects_use_eight_bytes(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    typedef unsigned long long Counter;
                    struct Pair { char tag; Counter count; int guard; };
                    int main() {
                        U64 values[2];
                        struct Pair packet;
                        if (sizeof(I64) != 8 || sizeof(U64) != 8 ||
                            sizeof(int64_t) != 8 || sizeof(uint64_t) != 8 ||
                            sizeof(long long) != 8 || sizeof(Counter) != 8 ||
                            sizeof(values) != 16 || sizeof(packet) != 16)
                            return 1;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_literals_and_carry_keep_both_words(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    U64 payload = 0x0123456789abcdefULL;
                    int main() {
                        U64 total = 0xffffffffu;
                        total = total + 2;
                        if ((unsigned int)total != 1 || total <= 0xffffffffu)
                            return 1;
                        if (payload != 81985529216486895LLU ||
                            (unsigned int)payload != 0x89abcdefu)
                            return 2;
                        if ((I64)-1LL >= 0 || (U64)-1LL < payload)
                            return 3;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_division_and_remainder_preserve_both_words(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    int main() {
                        U64 numerator = 0xfedcba9876543210ULL;
                        U64 denominator = 0x100000003ULL;
                        if (numerator / denominator != 0xfedcba95ULL ||
                            numerator % denominator != 0x79be0251ULL)
                            return 1;
                        I64 negative = -0x100000003LL;
                        if (negative / 7 != -613566757LL || negative % 7 != -0)
                            return 2;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_division_matches_an_independent_oracle(self):
        from random import Random

        pairs = Random(37)
        maximum = (1 << 64) - 1
        minimum = -(1 << 63)
        unsigned = [(0, 7), (maximum, 1), (maximum, 0xffffffff),
                    (maximum, 0x100000000), (maximum, maximum), (17, maximum)]
        unsigned += [(pairs.getrandbits(64), pairs.getrandbits(bits) or 1)
                     for bits in (32, 64) for _ in range(12)]
        signed = [(minimum, 1), (minimum, -3), (minimum, minimum),
                  (minimum, 0x100000001), (37, -9), (-37, 9), (-37, -9),
                  (0, -1), (-1, -2), ((1 << 63) - 1, -0x100000003)]
        signed += [(pairs.randrange(minimum, 1 << 63),
                    pairs.randrange(-(1 << bits), 1 << bits) or 1)
                   for bits in (31, 63) for _ in range(12)]

        def signed_literal(value):
            if value == minimum:
                return "(-9223372036854775807LL - 1LL)"
            return f"({value}LL)"

        def unsigned_literal(value):
            return f"0x{value:x}ULL"

        source = [
            "int unsigned_matches(U64 n, U64 d, U64 q, U64 r) {"
            " return n / d == q && n % d == r; }",
            "int signed_matches(I64 n, I64 d, I64 q, I64 r) {"
            " return n / d == q && n % d == r; }",
            "int main() {",
        ]
        cases = []
        for n, d in unsigned:
            q, r = divmod(n, d)
            cases.append(("unsigned_matches", map(unsigned_literal, (n, d, q, r))))
        for n, d in signed:
            q = abs(n) // abs(d)
            if (n < 0) != (d < 0):
                q = -q
            cases.append(("signed_matches", map(signed_literal, (n, d, q, n - q * d))))
        for number, (function, arguments) in enumerate(cases, 1):
            source.append(f"if (!{function}({', '.join(arguments)})) return {number};")
        source.append("return 0; }")

        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("\n".join(source), aot=aot)
                detail = result.stdout + result.stderr
                if 1 <= result.returncode <= len(unsigned) + len(signed):
                    detail += f" division case {result.returncode}"
                self.assertEqual(result.returncode, 0, detail)

    def test_wide_integer_division_rejects_a_pointer_operand(self):
        for aot in (False, True):
            with self.subTest(aot=aot), tempfile.TemporaryDirectory() as folder:
                source = "int main() { U64 n = 0x100000001ULL; U64 *p; return n / p; }"
                result, output, _ = self._compile(Path(folder), source, aot=aot)
                self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                self.assertIn("wide binary operator requires integer operands", result.stderr)
                self.assertFalse(output.exists())

    def test_wide_integer_compound_assignments_compute_at_wide_width(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    int main() {
                        U64 value = 0xffffffffu;
                        value += 2;
                        if (value != 0x100000001ULL) return 1;
                        value *= 3;
                        value -= 2u;
                        if (value != 0x300000001ULL) return 2;
                        value /= 0x100000000ULL;
                        if (value != 3) return 3;
                        value %= 2;
                        if (value != 1) return 4;
                        value <<= 63;
                        value |= 0x3ULL;
                        value ^= 0x1ULL;
                        value &= 0xfffffffffffffffeULL;
                        value >>= 63;
                        if (value != 1) return 5;
                        I64 signed_value = -0x100000003LL;
                        signed_value >>= 32ULL;
                        if (signed_value != -2) return 6;
                        int word = 7;
                        word /= 0x100000000ULL;
                        if (word != 0) return 7;
                        word = -8;
                        word >>= 1ULL;
                        if (word != -4) return 8;
                        I16 half = -12345;
                        half %= 0x100000000LL;
                        if (half != -12345) return 9;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_compound_assignments_keep_the_derived_address(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    struct Slot { U64 count; int guard; };
                    int calls;
                    U64 *select_slot(U64 *p) {
                        calls++;
                        return p;
                    }
                    int main() {
                        U64 values[2];
                        values[0] = 0x500000013ULL;
                        values[1] = 0x600000019ULL;
                        *select_slot(values) /= 0x100000000ULL;
                        if (calls != 1 || values[0] != 5 || values[1] != 0x600000019ULL)
                            return 1;
                        int index = 0;
                        values[index++] += 0x100000003ULL;
                        if (index != 1 || values[0] != 0x100000008ULL)
                            return 2;
                        struct Slot slot;
                        slot.guard = 41;
                        slot.count = values[0];
                        slot.count %= 0x100000005ULL;
                        if (slot.count != 3 || slot.guard != 41)
                            return 3;
                        int words[2];
                        words[0] = 123;
                        words[1] = 45;
                        index = 0;
                        words[index++] /= 0x100000000ULL;
                        if (index != 1 || words[0] != 0 || words[1] != 45)
                            return 4;
                        I16 shorts[2];
                        shorts[0] = -321;
                        shorts[1] = 82;
                        shorts[0] %= 0x100000000LL;
                        if (shorts[0] != -321 || shorts[1] != 82)
                            return 5;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_updates_preserve_the_exact_postfix_value(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    struct Slot { U64 count; int guard; };
                    U64 global = 0xffffffffffffffffULL;
                    int calls;
                    I64 advance(I64 n) { return ++n; }
                    U64 *pick(U64 *p) {
                        calls++;
                        return p;
                    }
                    int main() {
                        U64 value = 0xffffffffu;
                        if (value++ != 0xffffffffu || value != 0x100000000ULL)
                            return 1;
                        if (++global != 0 || global-- != 0 || global != 0xffffffffffffffffULL)
                            return 2;
                        if (advance(-0x100000002LL) != -0x100000001LL)
                            return 3;
                        U64 values[2];
                        values[0] = 0x1100000000ULL;
                        values[1] = 0x2500000000ULL;
                        int i = 0;
                        if (values[i++]-- != 0x1100000000ULL || i != 1 ||
                            values[0] != 0x10ffffffffULL || values[1] != 0x2500000000ULL)
                            return 4;
                        if ((*pick(values))++ != 0x10ffffffffULL || calls != 1 ||
                            values[0] != 0x1100000000ULL)
                            return 5;
                        U64 *pointer = values;
                        if (pointer++ != values || pointer != &values[1])
                            return 6;
                        struct Slot slot;
                        slot.count = 0x200000003ULL;
                        slot.guard = 71;
                        slot.count--;
                        if (--slot.count != 0x200000001ULL || slot.guard != 71)
                            return 7;
                        struct Slot slots[2];
                        slots[0].count = 0x100000000ULL;
                        slots[1].count = 0x200000000ULL;
                        i = 0;
                        slots[i++].count--;
                        if (i != 1 || slots[0].count != 0xffffffffULL ||
                            slots[1].count != 0x200000000ULL)
                            return 8;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_class_methods_use_the_cdecl_result_pair(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    class Counter {
                        U64 value;
                        U64 Add(U64 amount, int offset) {
                            self->value += amount;
                            return self->value + offset;
                        }
                    };
                    int main() {
                        Counter counter;
                        counter.value = 0x200000001ULL;
                        if (counter.Add(0x100000005ULL, 2) != 0x300000008ULL)
                            return 1;
                        if (counter.value != 0x300000006ULL)
                            return 2;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_const_wide_destinations_reject_mutation(self):
        cases = (
            "const U64 x = 0xffffffffu; x++;",
            "const U64 x = 0xffffffffu; x += 2;",
            "const U64 values[1]; values[0] /= 2;",
            "const U64 *p; *p %= 2;",
            "const struct Slot slot; slot.value -= 2;",
        )
        for aot in (False, True):
            for statement in cases:
                with self.subTest(aot=aot, statement=statement), tempfile.TemporaryDirectory() as folder:
                    source = "struct Slot { U64 value; }; void main() {" + statement + "}"
                    result, _, _ = self._compile(Path(folder), source, aot=aot)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertIn("requires a modifiable scalar lvalue", result.stderr)

    def test_wide_integer_arithmetic_preserves_sign_and_cross_products(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    int main() {
                        U64 x = 0x100000003ULL;
                        U64 y = 0x200000007ULL;
                        if (x * y != 0xd00000015ULL) return 1;
                        if ((1ULL << 63) != 0x8000000000000000ULL) return 2;
                        if ((x << 32u) != 0x300000000ULL) return 3;
                        if ((x >> 32) != 1 || (-x >> 32) != 0xfffffffeULL) return 4;
                        I64 negative = -0x100000003LL;
                        if ((negative >> 32ULL) != -2LL) return 5;
                        if ((0x80000000u >> 31ULL) != 1) return 6;
                        if (!0x100000000ULL || (x & ~0xffffffffULL) != 0x100000000ULL)
                            return 7;
                        if ((x ^ y) != 0x300000004ULL || (x | y) != 0x300000007ULL)
                            return 8;
                        if (x - y != 0xfffffffefffffffcULL) return 9;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_cdecl_slots_and_returns(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    typedef U64 (*Probe)(int, U64, int, I64);
                    U64 probe(int left, U64 high, int right, I64 bias) {
                        if (left != 3 || right != 19 || high != 0x700000011ULL || bias != -7)
                            return 0;
                        return high + bias;
                    }
                    int main() {
                        Probe indirect = probe;
                        if (probe(3, 0x700000011ULL, 19, -7) != 0x70000000aULL)
                            return 1;
                        if (indirect(3, 0x700000011ULL, 19, -7) != 0x70000000aULL)
                            return 2;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_derived_objects_and_conditional_lanes(self):
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run("""
                    struct Packet { U64 count; int guard; };
                    struct Packet global;
                    int main() {
                        int selector = 1;
                        U64 a = 1ULL, b = 0x200000000ULL, third;
                        U64 values[2];
                        U64 *pointer = values;
                        if (third != 0) return 6;
                        values[0] = a;
                        pointer[1] = b;
                        global.guard = 41;
                        global.count = selector ? -1 : 2ULL;
                        if (global.count != 0xffffffffffffffffULL || global.guard != 41)
                            return 1;
                        if (*(pointer + 1) != b || pointer[0] != a)
                            return 2;
                        *(pointer + 1) = (selector ? 0x900000000ULL : 1);
                        if (pointer[1] != 0x900000000ULL || pointer[0] != a)
                            return 3;
                        if ((0 ? 0x900000000ULL : -3) != 0xfffffffffffffffdULL)
                            return 4;
                        if (sizeof(values[0]) != 8 || sizeof(*pointer) != 8 ||
                            sizeof(pointer) != 4)
                            return 5;
                        return 0;
                    }
                """, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_wide_integer_literal_diagnostics(self):
        cases = (
            ("18446744073709551616ULL", "integer literal overflow"),
            ("9223372036854775808LL", "integer literal overflow"),
            ("0x10000000000000000ULL", "integer literal overflow"),
            ("1UlL", "invalid integer literal suffix"),
            ("1LuL", "invalid integer literal suffix"),
            ("1UU", "invalid integer literal suffix"),
        )
        for literal, diagnostic in cases:
            with self.subTest(literal=literal), tempfile.TemporaryDirectory() as temporary:
                result, _, _ = self._compile(Path(temporary), f"U64 value = {literal};")
                self.assertEqual(result.returncode, 2, result.stderr)
                self.assertIn(diagnostic, result.stderr)

    def test_integer_suffix_counts_toward_the_numeric_literal_limit(self):
        accepted_literals = (
            "0" * 94 + "u",
            "0x" + "0" * 92 + "U",
        )
        rejected_literals = (
            "0" * 95 + "u",
            "0x" + "0" * 93 + "U",
        )
        for literal in accepted_literals:
            self.assertEqual(len(literal), 95)
            with self.subTest(literal=literal), tempfile.TemporaryDirectory(
                prefix="private-cupidc-integer-suffix-limit-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code, data_path = self._compile(
                    Path(temporary),
                    f"unsigned int value = {literal};\n",
                )
                self.assertEqual(
                    result.returncode,
                    0,
                    result.stdout + result.stderr,
                )
                self.assertEqual(data_path.read_bytes()[:4], b"\0" * 4)

        for literal in rejected_literals:
            self.assertEqual(len(literal), 96)
            with self.subTest(literal=literal), tempfile.TemporaryDirectory(
                prefix="private-cupidc-integer-suffix-overflow-",
                ignore_cleanup_errors=True,
            ) as temporary:
                result, _code, _data = self._compile(
                    Path(temporary),
                    f"unsigned int value = {literal};\n",
                )
                self.assertEqual(
                    result.returncode,
                    2,
                    result.stdout + result.stderr,
                )
                self.assertIn(
                    "numeric literal exceeds 95 characters",
                    result.stderr,
                )
                self.assertNotIn("unexpected token", result.stderr)

        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-integer-suffix-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            result, _code, data_path = self._compile_after_failure(
                Path(temporary),
                f"unsigned int broken = {rejected_literals[0]};",
                "int recovered = 7;",
            )
            self.assertEqual(
                result.returncode,
                0,
                result.stdout + result.stderr,
            )
            self.assertEqual(
                data_path.read_bytes()[:4],
                bytes.fromhex("07000000"),
            )
