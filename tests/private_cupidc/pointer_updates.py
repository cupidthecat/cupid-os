## @file pointer_updates.py
#  @brief Check pointer qualification, indexing and writes through call results.

import tempfile
from pathlib import Path


class PointerUpdateCases:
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
