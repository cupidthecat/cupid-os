## @file
#  @brief Check private CupidC integer expressions and storage.

"""Private compiler integers execution cases."""

from .harness import (Path, REPO_ROOT, tempfile)

class Integers1Cases:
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

    def test_indirect_integer_indexed_updates_keep_old_and_new_values(self):
        self._assert_halfword_runtime(r'''
            int main() {
                int a[3];
                U16 h[3];
                I16 s[3];
                char b[3];
                unsigned int u[2];
                int i;
                a[0] = 41;
                a[1] = 99;
                h[0] = 65535;
                h[1] = 54321;
                s[0] = -32768;
                s[1] = 123;
                b[0] = 255;
                b[1] = 123;
                u[0] = 4294967295u;
                i = 0;
                if (a[i++]++ != 41 || i != 1 || a[0] != 42 || a[1] != 99)
                    return 1;
                if (++h[0] != 0 || h[0] != 0 || h[1] != 54321)
                    return 2;
                if (s[0]-- != -32768 || s[0] != 32767 || s[1] != 123)
                    return 3;
                if (++b[0] != 0 || b[0] != 0 || b[1] != 123)
                    return 4;
                if (u[0]++ != 4294967295u || u[0] != 0)
                    return 5;
                if (--a[0] != 41 || a[0]-- != 41 || a[0] != 40)
                    return 6;
                return 0;
            }        ''')

    def test_indirect_integer_pointer_designators_execute_once(self):
        self._assert_halfword_runtime(r'''
            I16 data[3];
            int calls;
            I16 *pick() {
                calls++;
                return data + 1;
            }
            int main() {
                I16 *p;
                int old;
                data[0] = 123;
                data[1] = 12;
                data[2] = 456;
                p = data + 1;
                if (++*p != 13 || (*p)++ != 13 || *p != 14)
                    return 1;
                old = (*pick())--;
                if (old != 14 || data[1] != 13 || calls != 1)
                    return 2;
                if (--*pick() != 12 || calls != 2 || data[0] != 123 || data[2] != 456)
                    return 3;
                return 0;
            }        ''')

    def test_indirect_integer_record_and_row_updates(self):
        self._assert_halfword_runtime(r'''
            struct R {
                int a;
                U16 b;
                I16 c;
            };
            int calls;
            struct R rows[2];
            struct R *pick() {
                calls++;
                return rows;
            }
            int main() {
                int grid[2][3];
                int i;
                rows[0].a = 10;
                rows[0].b = 65535;
                rows[0].c = -1;
                if (rows[0].a++ != 10 || rows[0].a != 11)
                    return 1;
                if (++pick()->b != 0 || rows[0].b != 0 || calls != 1)
                    return 2;
                if (rows[0].c-- != -1 || rows[0].c != -2)
                    return 3;
                grid[1][2] = 17;
                i = 1;
                if (grid[i++][2]++ != 17 || grid[1][2] != 18 || i != 2)
                    return 4;
                return 0;
            }        ''')

    def test_indirect_integer_statement_and_for_updates(self):
        self._assert_halfword_runtime(r'''
            struct R {
                int a;
            };
            int main() {
                int a[1];
                I16 s[1];
                int i;
                struct R r;
                a[0] = 5;
                s[0] = -3;
                r.a = 9;
                a[0]++;
                s[0]--;
                r.a++;
                r.a--;
                if (a[0] != 6 || s[0] != -4 || r.a != 9)
                    return 1;
                for (i = 0; i < 3; a[0]++) {
                    i++;
                }
                if (a[0] != 9)
                    return 2;
                return 0;
            }        ''')

    def test_indirect_integer_nonmodifiable_results_reject_and_recover(self):
        for body in ('int a[2];return (a[0]+1)++;', 'int a[2];return ++&a[0];', 'int a[2];return ((int)a[0])++;'):
            with self.subTest(body=body), tempfile.TemporaryDirectory() as temporary:
                p = Path(temporary)
                r, _, _ = self._compile_after_failure(p, 'int main(){' + body + '}', 'int main(){int a[1];a[0]=4;return ++a[0]-5;}', same_state=True)
                self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
                self.assertIn('increment or decrement requires', r.stderr)
                executed = self._run_i386(p, int(r.stdout.strip()))
                self.assertEqual(executed.returncode, 0, executed.stdout + executed.stderr)

    def test_indirect_integer_const_rows_and_pointer_slots_are_not_integer_updates(self):
        cases = (('int main(){const int a[2];return ++a[0];}', 'modifiable scalar lvalue'), ('int main(){int a[2][3];return ++a[0];}', 'requires a scalar variable'), ('int main(){int a[2];int *slots[1];slots[0]=a;slots[0]++;return 0;}', 'indirect increment or decrement'), ('int main(){int a[2];int *slots[1];slots[0]=a;return ++slots[0];}', 'indirect increment or decrement'))
        for source, diagnostic in cases:
            for aot in (False, True):
                with self.subTest(source=source, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn(diagnostic, result.stdout + result.stderr)

    def test_indirect_integer_member_update_uses_destination_qualification(self):
        self._assert_halfword_runtime('struct R{int a;};int main(){const int enabled=1;struct R r;r.a=4;if(enabled)r.a++;return r.a-5;}')
        for source in ('struct R{int a;};int main(){const struct R r;r.a++;return 0;}',):
            for aot in (False, True):
                with self.subTest(source=source, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn('modifiable scalar lvalue', result.stdout + result.stderr)

    def test_installed_integer_update_demo_runs_in_jit_and_aot(self):
        source = (REPO_ROOT / "src/apps/bin/feature23_full_access.cc").read_text(
            encoding="utf-8")
        start = source.index("I32 feature23_integer_update_probe() {")
        end = source.index("I32 feature23_pointer_difference_probe()", start)
        self._assert_halfword_runtime(
            source[start:end] +
            "\nint main() { return feature23_integer_update_probe(); }")

    def test_halfword_scalar_addresses_use_declared_strides(self):
        self._assert_halfword_runtime('''
            U16 global_unsigned; I16 global_signed;
            int check(U16 parameter_unsigned, I16 parameter_signed) {
                U16 local_unsigned; I16 local_signed;
                static U16 static_unsigned; static I16 static_signed;
                if ((U32)(&local_unsigned + 1) - (U32)&local_unsigned != 2) return 1;
                if ((U32)(1 + &local_signed) - (U32)&local_signed != 2) return 2;
                if ((U32)(&parameter_unsigned + 1) - (U32)&parameter_unsigned != 2) return 3;
                if ((U32)(&parameter_signed - 1) - (U32)&parameter_signed != 4294967294u) return 4;
                if ((U32)(&static_unsigned + 1) - (U32)&static_unsigned != 2) return 5;
                if ((U32)(&static_signed + 1) - (U32)&static_signed != 2) return 6;
                if ((U32)(&global_unsigned + 1) - (U32)&global_unsigned != 2) return 7;
                if ((U32)(&global_signed + 1) - (U32)&global_signed != 2) return 8;
                return 0;
            }
            int main() { return check(1, -1); }
        ''')

    def test_halfword_array_sizeof_descends_through_rows(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 grid[2][3]; I16 cube[2][3][4];
                if (sizeof(*grid) != 6 || sizeof(**grid) != 2) return 1;
                if (sizeof(*cube) != 24 || sizeof(**cube) != 8 || sizeof(***cube) != 2) return 2;
                return 0;
            }
        ''')

    def test_halfword_cast_failure_recovers_and_keeps_explicit_address_casts(self):
        for target in ('U16', 'I16'):
            with self.subTest(target=target):
                with tempfile.TemporaryDirectory(prefix='private-halfword-cast-recovery-') as temporary:
                    root = Path(temporary)
                    result, _code, _data = self._compile_after_failure(
                        root,
                        'int main() { float4 value = {1.0f, 2.0f, 3.0f, 4.0f}; return (' + target + ')value; }',
                        '''U16 global;
                           int main() {
                               if ((U16)&global != ((U32)&global & 65535u)) return 1;
                               if ((I16)&global != (I16)((U32)&global & 65535u)) return 2;
                               if ((U16)65537 != 1 || (I16)65535 != -1) return 3;
                               return 0;
                           }''',
                        same_state=True,
                    )
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    executed = self._run_i386(root, int(result.stdout.strip()))
                    self.assertEqual(executed.returncode, 0, executed.stdout + executed.stderr)

    def test_halfword_native_class_methods_normalize_signed_and_unsigned_results(self):
        self._assert_halfword_runtime('''
            class Device { I32 marker; };
            int main() {
                Device device;
                device.marker = 4951;
                if (device.ReadPort() != 65000) return 1;
                if (device.ReadSigned() != -1) return 2;
                return 0;
            }
        ''')

    def test_halfword_native_failures_recover_same_state(self):
        with tempfile.TemporaryDirectory(prefix='private-halfword-native-recovery-') as temporary:
            root = Path(temporary)
            result, _code, _data = self._compile_after_two_failures(root,
                'int main() { return bind(31); }',
                'int main() { return accept(31, 0, 1.0); }',
                'int main() { return htons(70196.75) == 13330 ? 0 : 1; }')
            self.assertEqual(result.returncode, 0, result.stderr)
            executed = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(executed.returncode, 0, executed.stdout + executed.stderr)

    def test_halfword_global_integer_initializers_accept_character_constants(self):
        self._assert_halfword_runtime(r'''
            U16 values[4] = {'A', '\n', 'B' + 1, 65537};
            I16 signed_values[3] = {-'A', '\t', 65535};
            char bytes[3] = {'C', 0, 'D' - 1};
            int words[2] = {'E' * 2, ('F')};
            int main() {
                if (values[0] != 65 || values[1] != 10 || values[2] != 67 || values[3] != 1) return 1;
                if (signed_values[0] != -65 || signed_values[1] != 9 || signed_values[2] != -1) return 2;
                if (bytes[0] != 67 || bytes[1] != 0 || bytes[2] != 67) return 3;
                if (words[0] != 138 || words[1] != 70) return 4;
                return 0;
            }
        ''')

    def test_static_integer_arrays_keep_typed_constant_initializers(self):
        self._assert_halfword_runtime(r'''
            int step() {
                static U16 ports[3] = {65537, 54321,};
                static I16 signed_words[2] = {65535, -32768};
                static char bytes[3] = {'A', '\n'};
                static unsigned int words[2] = {2147483648u, 4294967295u};
                if (ports[1] != 54321 || ports[2] != 0) return 1;
                if (signed_words[0] != -1 || signed_words[1] != -32768) return 2;
                if (bytes[0] != 65 || bytes[1] != 10 || bytes[2] != 0) return 3;
                if (words[0] != 2147483648u || words[1] != 4294967295u) return 4;
                int previous = ports[0];
                ports[0] += 1;
                return previous;
            }
            int main() {
                if (step() != 1 || step() != 2 || step() != 3) return 5;
                return 0;
            }
        ''')

    def test_static_integer_array_typedefs_keep_constant_data(self):
        self._assert_halfword_runtime('''
            typedef U16 Ports[3];
            int main() {
                static Ports ports = {65537, 65535};
                if (sizeof(ports) != 6 || ports[0] != 1 || ports[1] != 65535 || ports[2] != 0) return 1;
                return 0;
            }
        ''')

    def test_repl_integer_arrays_keep_typed_initializers_across_units(self):
        result = self._compile_repl_and_run((
            r"U16 ports[3] = {65537, 54321,}; I16 signed_words[2] = {65535, -32768};",
            r"char bytes[3] = {'A', '\n'}; unsigned int words[2] = {2147483648u, 4294967295u};",
            '''int main() {
                if (ports[0] != 1 || ports[1] != 54321 || ports[2] != 0) return 1;
                if (signed_words[0] != -1 || signed_words[1] != -32768) return 2;
                if (bytes[0] != 65 || bytes[1] != 10 || bytes[2] != 0) return 3;
                if (words[0] != 2147483648u || words[1] != 4294967295u) return 4;
                return 0;
            }''',
        ))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_repl_integer_array_typedefs_keep_constant_data(self):
        result = self._compile_repl_and_run((
            "typedef I16 Samples[3];",
            "Samples values = {65535, -32768,};",
            "int main() { return values[0] != -1 || values[1] != -32768 || values[2] != 0; }",
        ))
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_static_and_repl_integer_lists_reject_bad_constants(self):
        failures = (
            ("U16 values[1] = {1, 2};", "too many integer array initializers"),
            ("I16 values[1] = {1 / 0};", "division by zero"),
            ("U16 values[1] = {native_mixed(1, 2, 3, 4)};", "constant"),
        )
        for declaration, diagnostic in failures:
            for context, repl, aot in (
                ("static JIT", False, False),
                ("static AOT", False, True),
                ("persistent REPL", True, False),
            ):
                source = declaration if repl else (
                    "int main() { static " + declaration + " return 0; }")
                with self.subTest(declaration=declaration, context=context):
                    with tempfile.TemporaryDirectory(prefix="private-integer-list-negative-") as temporary:
                        result, _code, _data = self._compile(Path(temporary), source, repl=repl, aot=aot)
                    self.assertEqual(result.returncode, 2, result.stdout + result.stderr)
                    self.assertIn(diagnostic, result.stderr)

    def test_repl_integer_list_failure_restores_data_and_names(self):
        with tempfile.TemporaryDirectory(prefix="private-integer-list-recovery-") as temporary:
            root = Path(temporary)
            result, _code, data = self._compile_repl_after_struct_failure(root, (
                "U16 baseline[2] = {31, 53};",
                "U16 poisoned[2] = {1, 2, 3};",
                "U16 poisoned[2] = {65537, 65535};",
                "int main() { return baseline[0] != 31 || baseline[1] != 53 || poisoned[0] != 1 || poisoned[1] != 65535; }",
            ))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertEqual(data.stat().st_size, 8)
            runtime = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

    def test_halfword_sizes_and_fixed_array_typedefs(self):
        self._assert_halfword_runtime('''
            typedef unsigned short Ports[3];
            int main() {
                Ports ports;
                if (sizeof(U16) != 2 || sizeof(I16) != 2 || sizeof(short) != 2) return 1;
                if (sizeof(unsigned short) != 2 || sizeof(Ports) != 6 || sizeof(ports) != 6) return 2;
                return 0;
            }
        ''')

    def test_halfword_casts_and_function_results_normalize(self):
        self._assert_halfword_runtime('''
            U16 unsigned_result() { return 65537; }
            I16 signed_result() { return 65535; }
            int main() {
                if ((U16)65537 != 1 || (I16)65535 != -1) return 1;
                if (unsigned_result() != 1 || signed_result() != -1) return 2;
                if ((unsigned short)70000 != 4464 || (short)32768 != -32768) return 3;
                if ((U16)65535.75 != 65535 || (I16)-32768.75 != -32768) return 4;
                return 0;
            }
        ''')

    def test_halfword_fixed_calls_preserve_order_and_complete_word_slots(self):
        self._assert_halfword_runtime('''
            int check(U16 u, double d, I16 s, int tail) {
                if (u != 65535 || d != 3.5 || s != -2 || tail != 31) return 1;
                return 0;
            }
            int main() {
                int i = 0;
                while (i < 3) {
                    if (check(65535.0, 3.5, 65534.0, 31.0) != 0) return 2;
                    i++;
                }
                return 0;
            }
        ''')

    def test_halfword_integer_promotions_remain_signed_word_operations(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 u = 65535; I16 s = -1;
                if (u + 1 != 65536 || u + s != 65534 || ~u != -65536) return 1;
                if (u < -1 || u / 2 != 32767 || s * 3 != -3) return 2;
                if ((u >> 1) != 32767 || ((I16)-32768 >> 1) != -16384) return 3;
                return 0;
            }
        ''')

    def test_halfword_prefix_postfix_and_compound_stores_normalize(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 u = 65535; I16 s = 32767;
                int old = u++;
                if (old != 65535 || u != 0) return 1;
                int before = --u;
                if (before != 65535 || u != 65535) return 2;
                int signed_before = ++s;
                if (signed_before != -32768 || s != -32768) return 3;
                u = 2; u /= 65536;
                if (u != 0) return 4;
                s = 32767; s += 1;
                if (s != -32768) return 5;
                return 0;
            }
        ''')

    def test_halfword_array_writes_preserve_neighboring_elements(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 words[3];
                words[1] = 12345; words[2] = 54321; words[0] = 65537;
                if (words[0] != 1 || words[1] != 12345 || words[2] != 54321) return 1;
                words[0] += 65535;
                if (words[0] != 0 || words[1] != 12345) return 2;
                words[1] = 2; words[1] /= 65536;
                if (words[1] != 0 || words[2] != 54321) return 3;
                return 0;
            }
        ''')

    def test_halfword_pointer_stride_and_dereference_compounds(self):
        self._assert_halfword_runtime('''
            int main() {
                I16 words[3]; words[0] = -2; words[1] = 31; words[2] = -32768;
                I16 *p = words;
                if (sizeof(*p) != 2 || *p != -2) return 1;
                p++;
                if (*p != 31) return 2;
                p = p + 1;
                if (*p != -32768) return 3;
                p--; *p = 2; *p /= 65536;
                if (words[1] != 0 || words[0] != -2 || words[2] != -32768) return 4;
                return 0;
            }
        ''')

    def test_numeric_mutations_reject_const_objects(self):
        cases = (
            ("const int target = 3; target = 4;", "assignment"),
            ("const short target = 3; target += 1;", "assignment"),
            ("const U64 target = 3; target++;", "increment or decrement"),
            ("const float target = 3; ++target;", "increment or decrement"),
            ("const double target = 3; target /= 2;", "assignment"),
            ("const double target[2]; target[0]--;", "increment or decrement"),
            ("const int target[2]; target[0] |= 4;", "assignment"),
            ("const int *target; *target = 3;", "assignment"),
            ("const int target = 1; *(&target) = 3;", "assignment"),
            ("const int *target; *(target + 1) = 3;", "assignment"),
            ("const int *target; *(1 + target) = 3;", "assignment"),
            ("int value; *((const int *)&value) = 3;", "assignment"),
            ("const int *target; int *other; *(0 ? target : other) = 3;", "assignment"),
            ("const int *target; *(0 ? 0 : target) = 3;", "assignment"),
            ("const double *target; target[0] += 3;", "assignment"),
            ("const Record target; target.inner.count = 4;", "assignment"),
            ("const Record target; target.inner.values[0]++;", "increment or decrement"),
            ("const Record target; ++target.inner.rate;", "increment or decrement"),
            ("Record target; target.immutable = 1;", "assignment"),
            ("Record target; target.readonly[0]++;", "increment or decrement"),
            ("Record target; target.pinned[0] = 4;", "assignment"),
        )
        records = """
            struct Inner { int count; double values[2]; float rate; };
            struct Record { Inner inner; const int immutable; const double readonly[1]; const int *pinned; };
        """
        for body, operation in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = records + "int main() { " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertRegex(result.stderr, rf"{operation} requires a modifiable (integer|scalar) lvalue")

    def test_const_record_blocks_writes_to_pointer_members(self):
        declarations = """
            typedef int (*Callback)(int);
            struct MemberRecord { int *data; const int *reader; Callback action; };
            struct Holder { struct MemberRecord records[1]; };
            struct PointerSlots { int *parts[2]; };
            int identity(int value) { return value; }
        """
        cases = (
            "const struct MemberRecord item; item.data = &other;",
            "const struct MemberRecord item; item.data += 1;",
            "const struct MemberRecord *view; view->data = &other;",
            "const struct MemberRecord row[2]; row[0].data = &other;",
            "const struct Holder owner; owner.records[0].data = &other;",
            "const struct Holder owner; owner.records[0].reader = &other;",
            "const struct PointerSlots item; item.parts[1] = &other;",
            "const struct MemberRecord row[2]; row[0].action = identity;",
            "const struct MemberRecord item; item.action = identity;",
        )
        for body in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + "int main() { int other = 1; " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("assignment requires a modifiable pointer lvalue", result.stderr)

    def test_const_pointer_objects_reject_assignment_and_update(self):
        declarations = """
            typedef int *IntPointer;
            typedef int *const FixedPointer;
            typedef int (*Callback)(int);
            int value;
            int other;
            int *const file_pointer = 0;
            struct Slots { int *const data; int *const items[2]; int (*const direct)(int); };
            int identity(int arg) { return arg; }
            int (*const file_callbacks[2])(int) = {identity, identity};
        """
        cases = (
            ("", "file_pointer = &other;", "assignment"),
            ("", "int *const fixed = &value; fixed = &other;", "assignment"),
            ("", "int *const fixed = &value; fixed += 1;", "assignment"),
            ("", "int *const fixed = &value; fixed++;", "increment or decrement"),
            ("", "int *const fixed = &value; ++fixed;", "increment or decrement"),
            ("", "static int *const fixed; fixed = &other;", "assignment"),
            ("", "FixedPointer fixed = &value; fixed = &other;", "assignment"),
            ("", "const IntPointer fixed = &value; fixed = &other;", "assignment"),
            ("", "const Callback action = identity; action = identity;", "assignment"),
            ("", "int (*const action)(int) = identity; action = identity;", "assignment"),
            ("", "file_callbacks[0] = identity;", "assignment"),
            ("", "int (*const actions[2])(int) = {identity, identity}; actions[0] = identity;", "assignment"),
            ("", "struct Slots owner; owner.data = &other;", "assignment"),
            ("", "struct Slots owner; owner.items[0] = &other;", "assignment"),
            ("", "struct Slots owner; owner.direct = identity;", "assignment"),
            ("", "FixedPointer row[2]; row[0] = &other;", "assignment"),
            ("int change(int *const fixed) { fixed = &other; return 0; }", "", "assignment"),
        )
        for function, body, operation in cases:
            for aot in (False, True):
                with self.subTest(function=function, body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + function + "int main() { " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0, result.stderr)
                    self.assertIn(f"{operation} requires a modifiable pointer lvalue", result.stderr)

    def test_const_pointer_objects_preserve_access_to_referenced_objects(self):
        source = """
            typedef int *IntPointer;
            typedef const int *ReadPointer, ReadValue;
            typedef int (*Callback)(int);
            struct Record { int payload; };
            int plus_two(int value) { return value + 2; }
            int (*const callbacks[2])(int) = {plus_two, plus_two};
            int update(int *const pair, const IntPointer slot,
                       struct Record *const record, const Callback call) {
                pair[0] += 2;
                *(pair + 1) = call(*slot);
                record->payload = pair[1];
                return record->payload;
            }
            int main() {
                int pair[2]; pair[0] = 3; pair[1] = 4;
                ReadPointer reader = pair + 1;
                reader = pair;
                struct Record record;
                if (update(pair, pair, &record, plus_two) != 7) return 1;
                if (reader[0] != 5 || pair[1] != 7) return 2;
                ReadValue original = reader[0];
                int (*const actions[1])(int) = {callbacks[1]};
                if (actions[0](original) != 7) return 3;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_pointer_qualification_survives_addressing_and_array_decay(self):
        cases = (
            ("const int value = 1; *(&value) = 2;", "integer"),
            ("const int values[2]; *(&values[0]) = 2;", "integer"),
            ("int value; ReadPointer reader = &value; *reader = 2;", "integer"),
            ("const int *reader; *(reader + 1) = 2;", "integer"),
            ("int *const fixed = 0; *(&fixed) = 0;", "(?:integer|pointer)"),
            ("int *const fixed = 0; *(int *const *)(&fixed) = 0;", "(?:integer|pointer)"),
        )
        for body, kind in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = "typedef const int *ReadPointer; int main() {" + body + "return 0;}"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertRegex(result.stderr, rf"assignment requires a modifiable {kind} lvalue")
        for aot in (False, True):
            with self.subTest(aot=aot), tempfile.TemporaryDirectory() as temporary:
                source = "int change(const int values[]) { values[0] = 2; return 0; } int main() { return 0; }"
                result, _, _ = self._compile(Path(temporary), source, aot=aot)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("assignment requires a modifiable integer lvalue", result.stderr)

    def test_repl_rejected_const_pointer_reassignment_keeps_the_pointer(self):
        with tempfile.TemporaryDirectory(prefix="private-repl-const-pointer-") as temporary:
            root = Path(temporary)
            result, _, _ = self._compile_repl_after_struct_failure(root, (
                "int *const frozen = 0;",
                "frozen = (int *)1;",
                "int main() { return frozen == 0 ? 0 : 1; }",
            ))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            runtime = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

    def test_const_pointer_results_reject_stores_through_calls(self):
        declarations = """
            typedef const int *(*Reader)(void);
            int value;
            const int *read(void) { return &value; }
            struct Readers { const int *(*raw)(void); Reader typed; };
            class Box {
                int value;
                const int *Read() { return &self->value; }
            };
        """
        cases = (
            "*read() = 3;",
            "Reader callback = read; *callback() += 3;",
            "const int *(*raw)(void) = read; *raw() = 3;",
            "struct Readers callbacks; callbacks.raw = read; *callbacks.raw() = 3;",
            "struct Readers callbacks; callbacks.typed = read; *callbacks.typed() = 3;",
            "const int *(*row[1])(void) = {read}; *row[0]() = 3;",
            "Box box; *box.Read() = 3;",
        )
        for body in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + "int main() { " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("assignment requires a modifiable integer lvalue", result.stderr)

    def test_named_halfword_pointer_mutations_use_the_pointee_stride(self):
        source = """
            I16 signed_words[4] = {91, 12, 13, 92};
            U16 unsigned_words[4] = {81, 60000, 501, 82};
            U16 *global_words;
            void update(I16 *words) {
                words[1] = -4;
                words[2] += 8;
                words[1]++;
            }
            int main() {
                update(signed_words);
                global_words = unsigned_words;
                U16 *const local_words = global_words + 2;
                I64 previous = -1;
                local_words[previous++] += 5000;
                global_words[2]--;
                if (previous != 0) return 3;
                if (signed_words[0] != 91 || signed_words[1] != -3 ||
                    signed_words[2] != 21 || signed_words[3] != 92) return 1;
                if (unsigned_words[0] != 81 || unsigned_words[1] != 65000 ||
                    unsigned_words[2] != 500 || unsigned_words[3] != 82) return 2;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_named_halfword_pointer_mutations_reject_const_pointees(self):
        for body, message in (
            ("words[1] = 7;", "assignment requires a modifiable integer lvalue"),
            ("words[1]++;", "increment or decrement requires a modifiable scalar lvalue"),
        ):
            source = "int main() { U16 data[2]; const U16 *words = data; " + body + " return 0; }"
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(message, result.stderr)

    def test_named_pointer_mutation_requires_a_sized_element(self):
        source = """
            struct Opaque;
            void update(struct Opaque *objects) { objects[1].field = 7; }
        """
        for aot in (False, True):
            with self.subTest(aot=aot), tempfile.TemporaryDirectory() as temporary:
                result, _, _ = self._compile(Path(temporary), source, aot=aot)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn("subscript requires a complete element type", result.stderr)

    def test_indexed_call_result_assignments_evaluate_the_destination_once(self):
        source = """
            I16 values[3];
            int calls;
            I16 *pick(void) { calls += 1; return values + 1; }
            int main() {
                int index = 0;
                values[0] = 71;
                values[2] = 9;
                pick()[index++] = -4;
                pick()[index++] += 3;
                if (calls != 2 || index != 2) return 1;
                if (values[0] != 71 || values[1] != -4 || values[2] != 12) return 2;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_indexed_call_result_assignments_respect_the_returned_scalar_type(self):
        source = """
            typedef U64 *(*WideWriter)(void);
            char bytes[2];
            U64 counts[2];
            double samples[2];
            char *pick_bytes(void) { return bytes; }
            U64 *pick_counts(void) { return counts; }
            double *pick_samples(void) { return samples; }
            int main() {
                WideWriter writer = pick_counts;
                pick_bytes()[1] = 211;
                writer()[1] = 0x100000001ULL;
                writer()[1] += 5u;
                pick_samples()[1] = 1.5;
                pick_samples()[1] *= 2.0;
                if (bytes[0] != 0 || bytes[1] != 211) return 1;
                if (counts[0] != 0 || counts[1] != 0x100000006ULL) return 2;
                if (samples[0] != 0.0 || samples[1] != 3.0) return 3;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_indexed_member_call_results_support_scalar_stores_and_updates(self):
        source = """
            I16 values[3];
            int calls;
            I16 *pick(int offset) { calls += 1; return values + offset; }
            typedef I16 *(*Writer)(int);
            struct Callbacks { I16 *(*raw)(int); Writer typed; };
            struct Wrapper { struct Callbacks callbacks; };
            class Counter {
                double samples[2];
                double *Pick() { calls += 1; return self->samples; }
            };
            int main() {
                int index = 0;
                struct Wrapper wrapper;
                struct Callbacks *callbacks = &wrapper.callbacks;
                wrapper.callbacks.raw = pick;
                callbacks->typed = pick;
                wrapper.callbacks.raw(1)[index++] = -4;
                callbacks->typed(1)[index++] += 9;
                I16 *(*row[1])(int) = {pick};
                int slot = 0;
                row[slot++](1)[--index]++;
                pick(0)[0]--;
                Counter counter;
                Counter *ptr = &counter;
                counter.Pick()[0] = 1.5;
                ptr->Pick()[0]++;
                counter.Pick()[1] = 3.0;
                ptr->Pick()[1]--;
                if (calls != 8 || index != 1 || slot != 1) return 1;
                if (values[0] != -1 || values[1] != -4 || values[2] != 10) return 2;
                return counter.samples[0] != 2.5 || counter.samples[1] != 2.0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_indexed_member_call_results_reject_const_stores_and_updates(self):
        declarations = """
            I16 value;
            const I16 *read(void) { return &value; }
            typedef const I16 *(*Reader)(void);
            struct Callbacks { const I16 *(*raw)(void); Reader typed; };
            class Counter { const I16 *Read() { return &value; } };
        """
        cases = (
            ("struct Callbacks c; c.raw = read; c.raw()[0] = 1;", "assignment requires a modifiable integer lvalue"),
            ("struct Callbacks c; c.typed = read; c.typed()[0]++;", "increment or decrement requires a modifiable scalar lvalue"),
            ("Counter c; c.Read()[0] += 1;", "assignment requires a modifiable integer lvalue"),
            ("const I16 *(*row[1])(void) = {read}; row[0]()[0] = 1;",
             "assignment requires a modifiable integer lvalue"),
            ("read()[0]--;", "increment or decrement requires a modifiable scalar lvalue"),
        )
        for body, diagnostic in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + "int main() { " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(diagnostic, result.stderr)

    def test_indexed_call_result_assignment_rejects_invalid_destinations_and_indices(self):
        declarations = """
            typedef const I16 *(*Reader)(void);
            I16 values[2];
            I16 *pick(void) { return values; }
            const I16 *read(void) { return values; }
            int count(void) { return 2; }
        """
        cases = (
            ("read()[0] = 7;", "assignment requires a modifiable integer lvalue"),
            ("Reader reader = read; reader()[0] += 7;", "assignment requires a modifiable integer lvalue"),
            ("count()[0] = 7;", "indexed call result assignment requires a pointer to a supported scalar"),
            ("pick()[1.5] = 7;", "subscript requires an integer index"),
        )
        for body, diagnostic in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + "int main() { " + body + " return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(diagnostic, result.stderr)

    def test_non_integer_indices_are_rejected_in_every_runtime_form(self):
        declarations = '''
            struct Box { int values[2]; };
            int values[2];
            int *pick(void) { return values; }
        '''
        cases = (
            'return values[1.25];',
            'return pick()[values];',
            'return 1[0];',
            'values[1.25] = 7; return 0;',
            'struct Box box; box.values[values] = 7; return 0;',
            'int grid[2][2]; grid[0][1.25] = 7; return 0;',
        )
        for body in cases:
            for aot in (False, True):
                with self.subTest(body=body, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + 'int main() { ' + body + ' }'
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertRegex(result.stderr, 'subscript requires (an integer|a pointer)')

    def test_signed_and_wide_indices_keep_the_same_address(self):
        source = '''
            int calls;
            I16 items[4];
            I16 *pick(void) { ++calls; return items + 1; }
            struct Box { I16 values[2]; };
            int main() {
                I64 previous = -1;
                U64 next = 1;
                struct Box box;
                I16 grid[2][2];
                pick()[previous++] = 5;
                pick()[next] = 9;
                box.values[next] = pick()[0 - 1];
                grid[next][next] = pick()[next];
                return previous != 0 || calls != 4 || items[0] != 5 || items[2] != 9 ||
                    box.values[next] != 5 || grid[next][next] != 9;
            }
        '''
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stderr)

    def test_pointer_result_signatures_keep_pointee_const(self):
        cases = (
            ("const int *read(void); int *read(void) { return 0; }",
             "function declaration does not match prior declaration"),
            ("int value; const int *read(void) { return &value; } int *(*bad)(void) = read;",
             "function-pointer initializer result does not match declaration"),
            ("const int value = 0; int *read(void) { return &value; }",
             "return discards const qualification from pointer target"),
            ("int use(const int *(*read)(void)) { *read() = 2; return 0; }",
             "assignment requires a modifiable integer lvalue"),
        )
        for declarations, diagnostic in cases:
            for aot in (False, True):
                with self.subTest(declarations=declarations, aot=aot), tempfile.TemporaryDirectory() as temporary:
                    source = declarations + "int main() { return 0; }"
                    result, _, _ = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(diagnostic, result.stderr)

    def test_const_pointer_results_allow_reads_and_mutable_results_allow_stores(self):
        source = """
            typedef const int *(*Reader)(void);
            int value;
            int *write(void) { return &value; }
            const int *read(void) { return write(); }
            int inspect(const int *(*callback)(void)) { return callback()[0]; }
            struct Readers { Reader callback; };
            struct Record { int value; };
            class Box {
                struct Record record;
                const int *Read() { return &self->record.value; }
                int *Write() { return &self->record.value; }
                const struct Record *View() { return &self->record; }
            };
            int main() {
                struct Readers readers; readers.callback = read;
                const int *(*row[1])(void) = {read};
                Box box;
                *write() = 4;
                *box.Write() = 5;
                if (inspect(read) != 4 || readers.callback()[0] != 4 || row[0]()[0] != 4)
                    return 1;
                return box.Read()[0] != 5 || box.View()->value != 5;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_const_record_does_not_qualify_a_separate_pointer_target(self):
        source = """
            typedef int (*Callback)(int);
            struct Target { int *data; const int *reader; Callback action; };
            struct Holder { struct Target *target; };
            int plus_two(int value) { return value + 2; }
            int update(const struct Holder *view, int *values) {
                view->target->data = values;
                view->target->reader = values + 1;
                view->target->action = plus_two;
                view->target->data[0] += 3;
                return view->target->action(view->target->reader[0]);
            }
            int main() {
                int values[2]; values[0] = 3; values[1] = 4;
                struct Target target;
                struct Holder owner; owner.target = &target;
                if (update(&owner, values) != 6 || values[0] != 6) return 1;
                if (target.data != values || target.reader != values + 1) return 2;
                return 0;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_repl_rejected_const_store_preserves_the_value(self):
        with tempfile.TemporaryDirectory(prefix="private-repl-const-store-") as temporary:
            root = Path(temporary)
            result, _, _ = self._compile_repl_after_struct_failure(root, (
                "const int word = 7;",
                "word = 12;",
                "int main() { return word == 7 ? 0 : 1; }",
            ))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            runtime = self._run_i386(root, int(result.stdout.strip()))
            self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

    def test_const_owners_leave_separate_pointer_targets_writable(self):
        source = """
            struct Inner { int value; };
            struct Record { int *data; Inner *inner; };
            int update(const Record *view) {
                view->data[0] += 2;
                view->inner->value++;
                ++view->data[0];
                ++view->inner->value;
                return view->data[0] + view->inner->value;
            }
            int main() {
                int values[2]; values[0] = 2; values[1] = 4;
                const int *reader = &values[0];
                reader = &values[1];
                reader--;
                const int immutable = 6;
                Inner inner; inner.value = 3;
                Record record; record.data = values; record.inner = &inner;
                if (update(&record) != 10) return 1;
                if (reader[0] != 5 || values[1] != 4) return 2;
                const int index = 1;
                *(values + index) += 2;
                *(index + values) += 1;
                return immutable == 6 && values[1] == 7 ? 0 : 3;
            }
        """
        for aot in (False, True):
            with self.subTest(aot=aot):
                result = self._compile_and_run(source, aot=aot)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_halfword_records_have_two_byte_fields_and_alignment(self):
        self._assert_halfword_runtime('''
            struct Pair { U16 a; I16 b; int tail; };
            int main() {
                struct Pair p;
                p.b = -2; p.tail = 31; p.a = 65537;
                if (sizeof(struct Pair) != 8 || p.a != 1 || p.b != -2 || p.tail != 31) return 1;
                p.a += 65535;
                if (p.a != 0 || p.b != -2 || p.tail != 31) return 2;
                return 0;
            }
        ''')

    def test_halfword_global_and_static_array_initializers(self):
        self._assert_halfword_runtime('''
            U16 global_words[2] = {65537, 65535};
            I16 global_value = 65535;
            int main() {
                static U16 local_words[2];
                local_words[0] = 65537; local_words[1] = 54321;
                if (sizeof(global_words) != 4 || global_words[0] != 1 || global_words[1] != 65535) return 1;
                if (global_value != -1 || sizeof(local_words) != 4 || local_words[0] != 1 || local_words[1] != 54321) return 2;
                return 0;
            }
        ''')

    def test_halfword_two_and_three_dimensional_arrays(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 grid[2][3]; I16 cube[2][2][2];
                grid[0][2] = 65537; grid[1][0] = 54321;
                cube[0][1][1] = 65535; cube[1][0][0] = 32768;
                if (sizeof(grid) != 12 || sizeof(cube) != 16) return 1;
                if (grid[0][2] != 1 || grid[1][0] != 54321) return 2;
                if (cube[0][1][1] != -1 || cube[1][0][0] != -32768) return 3;
                return 0;
            }
        ''')

    def test_halfword_rejects_invalid_short_declarations(self):
        for declaration in ('short float value;', 'short double value;', 'short char value;',
                            'long short value;', 'signed unsigned short value;',
                            'short short int value;', 'int short short value;'):
            for aot in (False, True):
                with self.subTest(declaration=declaration, aot=aot):
                    with tempfile.TemporaryDirectory(prefix='private-halfword-negative-') as temporary:
                        result, _code, _data = self._compile(Path(temporary), declaration, aot=aot)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn('short' if 'signed unsigned' not in declaration else 'both signed and unsigned',
                                  result.stdout + result.stderr)

    def test_halfword_pointer_addition_matches_other_object_widths(self):
        self._assert_halfword_runtime('''
            struct Pair { int a; int b; };
            int main() {
                int integers[3]; double doubles[3]; struct Pair records[2];
                integers[1] = 31; doubles[1] = 3.5; records[1].a = 43;
                int *ip = integers; double *dp = doubles; struct Pair *rp = records;
                ip = 1 + ip; dp = dp + 1; rp = rp + 1;
                if (*ip != 31 || *dp != 3.5 || rp->a != 43) return 1;
                U16 halves[3]; halves[1] = 54321;
                U16 *hp = halves; hp = 1 + hp;
                if (*hp != 54321) return 2;
                hp = hp - 1;
                if (hp != halves) return 3;
                return 0;
            }
        ''')

    def test_halfword_pointer_compound_addition_scales_indices(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 halves[3]; halves[1] = 54321;
                int words[3]; words[1] = 31;
                U16 *hp = halves; int *ip = words;
                hp += 1; ip += 1;
                if (*hp != 54321 || *ip != 31) return 1;
                hp -= 1; ip -= 1;
                if (hp != halves || ip != words) return 2;
                return 0;
            }
        ''')

    def test_halfword_global_integer_initializer_list_bounds(self):
        self._assert_halfword_runtime('''
            U16 halves[3] = {65537, 65535,};
            int words[3] = {31, -2, 43};
            char bytes[3] = {65, 66, 0};
            int main() {
                if (halves[0] != 1 || halves[1] != 65535 || halves[2] != 0) return 1;
                if (words[0] != 31 || words[1] != -2 || words[2] != 43) return 2;
                if (bytes[0] != 65 || bytes[1] != 66 || bytes[2] != 0) return 3;
                return 0;
            }
        ''')

    def test_halfword_global_initializer_rejects_excess_and_nonconstants(self):
        cases = (
            ('U16 values[1] = {1, 2};', 'too many integer array initializers'),
            ('U16 values[2] = {1 / 0};', 'division by zero'),
            ('int value() { return 1; } U16 values[2] = {value()};', 'constant'),
        )
        for source, diagnostic in cases:
            for aot in (False, True):
                with self.subTest(source=source, aot=aot):
                    with tempfile.TemporaryDirectory(prefix='private-halfword-initializer-negative-') as temporary:
                        result, _code, _data = self._compile(Path(temporary), source, aot=aot)
                    self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn(diagnostic, result.stdout + result.stderr)

    def test_halfword_trailing_width_qualifiers_match_prefix_spelling(self):
        self._assert_halfword_runtime('''
            int main() {
                int short signed a = 65535;
                unsigned int short b = 65537;
                if (sizeof(a) != 2 || sizeof(b) != 2 || a != -1 || b != 1) return 1;
                return 0;
            }
        ''')

    def test_halfword_explicit_unsigned_word_widening(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 u = 65535; I16 s = -1;
                if ((U32)u != 65535u || (unsigned int)u != 65535u) return 1;
                if ((U32)s != 4294967295u || (unsigned int)s != 4294967295u) return 2;
                return 0;
            }
        ''')

    def test_halfword_constant_metadata_matches_typed_null_values(self):
        self._assert_halfword_runtime('''
            typedef int (*Transform)(int);
            int main() {
                Transform first = (U16)65536;
                Transform second = (I16)65535 + 1;
                if (first != 0 || second != 0) return 1;
                return 0;
            }
        ''')
        for expression in ('(U16)65537', '(I16)65535'):
            with self.subTest(expression=expression):
                with tempfile.TemporaryDirectory(prefix='private-halfword-null-negative-') as temporary:
                    source = 'typedef int (*Transform)(int); int main() { Transform value = ' + expression + '; return 0; }'
                    result, _code, _data = self._compile(Path(temporary), source)
                self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn('function-pointer', result.stdout + result.stderr)

    def test_halfword_pointer_arithmetic_preserves_multidimensional_shape(self):
        self._assert_halfword_runtime('''
            int main() {
                U16 grid[3][3]; double lattice[3][2];
                grid[1][2] = 31; grid[2][1] = 54321; lattice[2][1] = 3.5;
                if ((grid + 1)[0][2] != 31) return 1;
                if (((grid + 1) + 1)[0][1] != 54321) return 2;
                if ((1 + grid)[0][2] != 31) return 3;
                if (((lattice + 1) + 1)[0][1] != 3.5) return 4;
                return 0;
            }
        ''')

    def test_fixed_integer_parameters_preserve_object_pointer_bits(self):
        result = self._compile_and_run(
            """
            int write_outputs(int value_out_address, int text_out_address) {
              int *value_out = value_out_address;
              char *text_out = text_out_address;
              *value_out = 37;
              text_out[0] = 'O';
              text_out[1] = 'S';
              text_out[2] = 0;
              return 0;
            }

            int main() {
              int value = 0;
              char text[3];
              if (write_outputs(&value, text) != 0) return 1;
              if (value != 37) return 2;
              if (text[0] != 'O' || text[1] != 'S' || text[2] != 0) {
                return 3;
              }
              return 0;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_fixed_unsigned_parameter_preserves_object_pointer_bits(self):
        result = self._compile_and_run(
            """
            int write_output(unsigned int output_address) {
              int *output = output_address;
              *output = 41;
              return 0;
            }

            int main() {
              int value = 0;
              if (write_output(&value) != 0) return 1;
              return value == 41 ? 0 : 2;
            }
            """
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_pointer_to_narrow_parameter_is_rejected_before_recovery(self):
        with tempfile.TemporaryDirectory(
            prefix="private-cupidc-pointer-word-recovery-",
            ignore_cleanup_errors=True,
        ) as temporary:
            root = Path(temporary)
            result, _code, _data = self._compile_after_failure(
                root,
                """
                void consume_byte(char value) {
                }

                int invalid_call() {
                  int value = 0;
                  consume_byte(&value);
                  return 0;
                }
                """,
                """
                int read_word(int address) {
                  int *pointer = address;
                  return *pointer;
                }

                int main() {
                  int value = 43;
                  return read_word(&value) == 43 ? 0 : 1;
                }
                """,
            )
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn(
                "cdecl argument type does not match fixed parameter",
                result.stderr,
            )
            entry_offset = int(result.stdout.strip())
            runtime = self._run_i386(root, entry_offset)
        self.assertEqual(runtime.returncode, 0, runtime.stdout + runtime.stderr)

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
