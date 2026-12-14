/**
 * @file transport.cc
 * @brief Test floating argument passing, returns and static initializers.
 *
 * Exercise the same values across local storage, calls and static data.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "floating.h"
#include "symbolic.h"
#include "tests/cupidc_static_long_double_control_fixture.h"
#include "tests/cupidc_static_long_double_integer_fixture.h"

static int validate_floating_transport_object(ctool_job_t *job,
                                              const ctool_elf32_object_t *object) {
    static const ctool_u32 float_patterns[] = {0x00000000u, 0x80000000u, 0x7f800000u, 0x7fc12345u};
    static const ctool_u32 double_patterns[][2] = {{0x00000000u, 0x00000000u},
                                                   {0x00000000u, 0x80000000u},
                                                   {0x00000000u, 0x7ff00000u},
                                                   {0x89abcdefu, 0x7ff81234u}};
    static const ctool_u32 promotion_patterns[][3] = {{0x00000000u, 0x00000000u, 0x00000000u},
                                                      {0x80000000u, 0x00000000u, 0x80000000u},
                                                      {0x3f800001u, 0x20000000u, 0x3ff00000u},
                                                      {0x00000001u, 0x00000000u, 0x36a00000u},
                                                      {0x7f800000u, 0x00000000u, 0x7ff00000u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_section_t *bss = obj_test_find_section(object, ".bss");
    const ctool_elf32_symbol_t *global_float = obj_test_find_symbol(object, "global_float");
    const ctool_elf32_symbol_t *global_double = obj_test_find_symbol(object, "global_double");
    const ctool_elf32_symbol_t *return_float = obj_test_find_symbol(object, "return_float");
    const ctool_elf32_symbol_t *return_double = obj_test_find_symbol(object, "return_double");
    const ctool_elf32_symbol_t *double_bits_xor = obj_test_find_symbol(object, "double_bits_xor");
    const ctool_elf32_symbol_t *read_double_xor = obj_test_find_symbol(object, "read_double_xor");
    ctool_u32 index;
    if (text == NULL || bss == NULL || global_float == NULL || global_double == NULL ||
        global_float->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        global_double->placement != CTOOL_ELF32_SYMBOL_DEFINED ||
        global_float->section_file_index != bss->file_index ||
        global_double->section_file_index != bss->file_index || global_float->size != 4u ||
        global_double->size != 8u || (global_float->value & 3u) != 0u ||
        (global_double->value & 3u) != 0u || text->contents.size != 4359u ||
        structure_text_fingerprint(text->contents) != 0x227adb6fu || bss->size != 24u ||
        object->symbol_count != 48u || object->relocation_count != 38u ||
        !wide_function_symbol_is_valid(object, text, return_float) ||
        !wide_function_symbol_is_valid(object, text, return_double) ||
        !wide_function_symbol_is_valid(object, text, double_bits_xor) ||
        !wide_function_symbol_is_valid(object, text, read_double_xor)) {
        (void)fprintf(stderr,
                      "floating transport inventory: text=%u fingerprint=%08x "
                      "bss=%u symbols=%u relocations=%u\n",
                      text == NULL ? 0u : (unsigned int)text->contents.size,
                      text == NULL ? 0u : (unsigned int)structure_text_fingerprint(text->contents),
                      bss == NULL ? 0u : (unsigned int)bss->size,
                      object == NULL ? 0u : (unsigned int)object->symbol_count,
                      object == NULL ? 0u : (unsigned int)object->relocation_count);
        return 0;
    }
    if (!validate_float_promotion_function(job, object, text, "promote_variadic_direct") ||
        !validate_float_promotion_function(job, object, text, "promote_variadic_indirect") ||
        !validate_float_promotion_function(job, object, text, "promote_open_direct") ||
        !validate_float_promotion_function(job, object, text, "promote_open_indirect")) {
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(float_patterns) / sizeof(float_patterns[0]));
         index++) {
        const ctool_u32 arguments[] = {float_patterns[index]};
        const ctool_u32 indirect_arguments[] = {return_float->value, float_patterns[index]};
        if (!expect_wide_oracle_low_result(job, object, text, "float_bits", arguments, 1u,
                                           float_patterns[index], "direct float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_float", arguments, 1u,
                                           float_patterns[index], "fixed-call float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "global_float_roundtrip", arguments,
                                           1u, float_patterns[index],
                                           "file-scope float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "static_float_roundtrip", arguments,
                                           1u, float_patterns[index],
                                           "block-static float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "pointer_float_roundtrip", arguments,
                                           1u, float_patterns[index],
                                           "pointer-derived float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "indexed_float_roundtrip", arguments,
                                           1u, float_patterns[index], "indexed float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "member_float_roundtrip", arguments,
                                           1u, float_patterns[index],
                                           "ordinary-member float transport") ||
            !expect_wide_oracle_low_result(job, object, text, "returned_float_bits", arguments, 1u,
                                           float_patterns[index], "x87 float return transport") ||
            !expect_wide_oracle_low_result(job, object, text, "nested_float_bits", arguments, 1u,
                                           float_patterns[index], "nested x87 float return") ||
            !expect_wide_oracle_low_result(job, object, text, "indirect_float_bits",
                                           indirect_arguments, 2u, float_patterns[index],
                                           "indirect x87 float return")) {
            return 0;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(double_patterns) / sizeof(double_patterns[0]));
         index++) {
        const ctool_u32 direct_arguments[] = {double_patterns[index][0], double_patterns[index][1]};
        const ctool_u32 variadic_arguments[] = {0x13579bdfu, double_patterns[index][0],
                                                double_patterns[index][1]};
        const ctool_u32 successive_arguments[] = {0x2468ace0u, 0x55667788u, 0x11223344u,
                                                  double_patterns[index][0],
                                                  double_patterns[index][1]};
        const ctool_u32 paired_arguments[] = {0x55667788u, 0x11223344u, double_patterns[index][0],
                                              double_patterns[index][1]};
        const ctool_u32 indirect_arguments[] = {return_double->value, double_patterns[index][0],
                                                double_patterns[index][1]};
        const ctool_u32 indirect_open_arguments[] = {
            double_bits_xor->value, double_patterns[index][0], double_patterns[index][1]};
        const ctool_u32 indirect_variadic_arguments[] = {
            read_double_xor->value, double_patterns[index][0], double_patterns[index][1]};
        ctool_u32 expected_xor = double_patterns[index][0] ^ double_patterns[index][1];
        if (!expect_wide_oracle_low_result(job, object, text, "double_low", direct_arguments, 2u,
                                           double_patterns[index][0],
                                           "direct double low transport") ||
            !expect_wide_oracle_low_result(job, object, text, "double_high", direct_arguments, 2u,
                                           double_patterns[index][1],
                                           "direct double high transport") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_double_low", direct_arguments,
                                           2u, double_patterns[index][0],
                                           "fixed-call double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "global_double_low_roundtrip",
                                           direct_arguments, 2u, double_patterns[index][0],
                                           "file-scope double low transport") ||
            !expect_wide_oracle_low_result(job, object, text, "global_double_high_roundtrip",
                                           direct_arguments, 2u, double_patterns[index][1],
                                           "file-scope double high transport") ||
            !expect_wide_oracle_low_result(job, object, text, "static_double_low_roundtrip",
                                           direct_arguments, 2u, double_patterns[index][0],
                                           "block-static double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "pointer_double_roundtrip",
                                           direct_arguments, 2u, expected_xor,
                                           "pointer-derived double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "indexed_double_roundtrip",
                                           direct_arguments, 2u, expected_xor,
                                           "indexed double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "member_double_roundtrip",
                                           direct_arguments, 2u, expected_xor,
                                           "ordinary-member double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "read_double_low", variadic_arguments,
                                           3u, double_patterns[index][0], "variadic double read") ||
            !expect_wide_oracle_low_result(job, object, text, "read_second_double_low",
                                           successive_arguments, 5u, double_patterns[index][0],
                                           "successive variadic double read") ||
            !expect_wide_oracle_low_result(job, object, text, "read_copied_double_low",
                                           variadic_arguments, 3u, double_patterns[index][0],
                                           "copied variadic double read") ||
            !expect_wide_oracle_low_result(job, object, text, "read_double_xor", variadic_arguments,
                                           3u, expected_xor, "complete variadic double read") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_variadic", direct_arguments,
                                           2u, double_patterns[index][0], "variadic double call") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_two_variadic",
                                           paired_arguments, 4u, double_patterns[index][0],
                                           "successive variadic double call") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_variadic_indirect",
                                           indirect_variadic_arguments, 3u, expected_xor,
                                           "indirect variadic double call") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_open_direct", direct_arguments,
                                           2u, expected_xor, "direct unprototyped double call") ||
            !expect_wide_oracle_low_result(job, object, text, "relay_open_indirect",
                                           indirect_open_arguments, 3u, expected_xor,
                                           "indirect unprototyped double call") ||
            !expect_wide_oracle_low_result(job, object, text, "discard_double", direct_arguments,
                                           2u, 0x6d3a9c51u, "discarded double transport") ||
            !expect_wide_oracle_low_result(job, object, text, "returned_double_low",
                                           direct_arguments, 2u, double_patterns[index][0],
                                           "x87 double low return transport") ||
            !expect_wide_oracle_low_result(job, object, text, "returned_double_high",
                                           direct_arguments, 2u, double_patterns[index][1],
                                           "x87 double high return transport") ||
            !expect_wide_oracle_low_result(job, object, text, "nested_double_low", direct_arguments,
                                           2u, double_patterns[index][0],
                                           "nested x87 double low return") ||
            !expect_wide_oracle_low_result(job, object, text, "nested_double_high",
                                           direct_arguments, 2u, double_patterns[index][1],
                                           "nested x87 double high return") ||
            !expect_wide_oracle_low_result(job, object, text, "indirect_double_low",
                                           indirect_arguments, 3u, double_patterns[index][0],
                                           "indirect double low return") ||
            !expect_wide_oracle_low_result(job, object, text, "indirect_double_high",
                                           indirect_arguments, 3u, double_patterns[index][1],
                                           "indirect double high return")) {
            return 0;
        }
    }
    for (index = 0u;
         index < (ctool_u32)(sizeof(promotion_patterns) / sizeof(promotion_patterns[0])); index++) {
        const ctool_u32 direct_arguments[] = {promotion_patterns[index][0]};
        const ctool_u32 indirect_variadic_arguments[] = {read_double_xor->value,
                                                         promotion_patterns[index][0]};
        const ctool_u32 indirect_open_arguments[] = {double_bits_xor->value,
                                                     promotion_patterns[index][0]};
        ctool_u32 expected = promotion_patterns[index][1] ^ promotion_patterns[index][2];
        if (!expect_wide_oracle_low_result(job, object, text, "promote_variadic_direct",
                                           direct_arguments, 1u, expected,
                                           "direct variadic float promotion") ||
            !expect_wide_oracle_low_result(job, object, text, "promote_variadic_indirect",
                                           indirect_variadic_arguments, 2u, expected,
                                           "indirect variadic float promotion") ||
            !expect_wide_oracle_low_result(job, object, text, "promote_open_direct",
                                           direct_arguments, 1u, expected,
                                           "direct unprototyped float promotion") ||
            !expect_wide_oracle_low_result(job, object, text, "promote_open_indirect",
                                           indirect_open_arguments, 2u, expected,
                                           "indirect unprototyped float promotion")) {
            return 0;
        }
    }
    return 1;
}

int run_floating_transport_object(const char *host_root) {
    static const ctool_u8 forged_integer_string[] = {0x5au};

    static const struct {
        ctool_u64 significand;
        ctool_u32 high_bits;
        const char *name;
    } canonical_instruction_payloads[] = {
        {0ull, 0u, "canonical x87 zero instruction"},
        {1ull, 0u, "canonical x87 subnormal instruction"},
        {0x8000000000000000ull, 0x7fffu, "canonical x87 positive infinity instruction"},
        {0x8000000000000000ull, 0xffffu, "canonical x87 negative infinity instruction"},
        {0xc000000000000000ull, 0x7fffu, "canonical x87 quiet NaN instruction"}};

    static const struct {
        ctool_u64 significand;
        ctool_u32 high_bits;
        const char *name;
    } rejected_instruction_payloads[] = {
        {0x8000000000000000ull, 0u, "x87 pseudo-denormal instruction"},
        {0x7fffffffffffffffull, 1u, "x87 unnormal instruction"},
        {0ull, 0x7fffu, "x87 pseudo-infinity instruction"},
        {0x4000000000000000ull, 0x7fffu, "x87 pseudo-NaN instruction"},
        {0x8000000000000000ull, 0x00013fffu, "x87 instruction metadata above 16 bits"}};

    static const char source_prefix[] =
        "typedef unsigned int u32;\n"
        "typedef __builtin_va_list va_list;\n"
        "typedef union { float value; u32 bits; } float_box;\n"
        "typedef union {\n"
        "  double value;\n"
        "  struct { u32 low; u32 high; } words;\n"
        "} double_box;\n"
        "typedef float (*float_callback)(float);\n"
        "typedef double (*double_callback)(double);\n"
        "typedef u32 (*variadic_callback)(u32, ...);\n"
        "typedef u32 (*open_callback)();\n"
        "u32 open_double_hash();\n"
        "float global_float;\n"
        "double global_double;\n"
        "u32 float_bits(float value) {\n"
        "  float_box box;\n"
        "  box.value = value;\n"
        "  return box.bits;\n"
        "}\n"
        "u32 double_low(double value) {\n"
        "  double_box box;\n"
        "  box.value = value;\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 double_high(double value) {\n"
        "  double_box box;\n"
        "  box.value = value;\n"
        "  return box.words.high;\n"
        "}\n"
        "u32 double_bits_xor(double value) {\n"
        "  double_box box;\n"
        "  box.value = value;\n"
        "  return box.words.low ^ box.words.high;\n"
        "}\n"
        "u32 relay_float(float value) { return float_bits(value); }\n"
        "u32 relay_double_low(double value) { return double_low(value); }\n"
        "u32 global_float_roundtrip(float value) {\n"
        "  global_float = value;\n"
        "  return float_bits(global_float);\n"
        "}\n"
        "u32 global_double_low_roundtrip(double value) {\n"
        "  global_double = value;\n"
        "  return double_low(global_double);\n"
        "}\n"
        "u32 global_double_high_roundtrip(double value) {\n"
        "  global_double = value;\n"
        "  return double_high(global_double);\n"
        "}\n"
        "u32 static_float_roundtrip(float value) {\n"
        "  static float state;\n"
        "  state = value;\n"
        "  return float_bits(state);\n"
        "}\n"
        "u32 static_double_low_roundtrip(double value) {\n"
        "  static double state;\n"
        "  state = value;\n"
        "  return double_low(state);\n"
        "}\n"
        "u32 pointer_float_roundtrip(float value) {\n"
        "  float local;\n"
        "  float *pointer = &local;\n"
        "  *pointer = value;\n"
        "  return float_bits(*pointer);\n"
        "}\n"
        "u32 pointer_double_roundtrip(double value) {\n"
        "  double local;\n"
        "  double *pointer = &local;\n"
        "  *pointer = value;\n"
        "  return double_bits_xor(*pointer);\n"
        "}\n"
        "u32 indexed_float_roundtrip(float value) {\n"
        "  float values[1];\n"
        "  values[0] = value;\n"
        "  return float_bits(values[0]);\n"
        "}\n"
        "u32 indexed_double_roundtrip(double value) {\n"
        "  double values[1];\n"
        "  values[0] = value;\n"
        "  return double_bits_xor(values[0]);\n"
        "}\n"
        "u32 member_float_roundtrip(float value) {\n"
        "  struct { float lane; } state;\n"
        "  state.lane = value;\n"
        "  return float_bits(state.lane);\n"
        "}\n"
        "u32 member_double_roundtrip(double value) {\n"
        "  struct { double lane; } state;\n"
        "  state.lane = value;\n"
        "  return double_bits_xor(state.lane);\n"
        "}\n";
    static const char source_suffix[] =
        "u32 read_double_low(u32 marker, ...) {\n"
        "  va_list arguments;\n"
        "  double_box box;\n"
        "  __builtin_va_start(arguments, marker);\n"
        "  box.value = __builtin_va_arg(arguments, double);\n"
        "  __builtin_va_end(arguments);\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 read_second_double_low(u32 marker, ...) {\n"
        "  va_list arguments;\n"
        "  double_box first;\n"
        "  double_box second;\n"
        "  __builtin_va_start(arguments, marker);\n"
        "  first.value = __builtin_va_arg(arguments, double);\n"
        "  second.value = __builtin_va_arg(arguments, double);\n"
        "  __builtin_va_end(arguments);\n"
        "  return second.words.low;\n"
        "}\n"
        "u32 read_copied_double_low(u32 marker, ...) {\n"
        "  va_list arguments;\n"
        "  va_list copied;\n"
        "  double_box box;\n"
        "  __builtin_va_start(arguments, marker);\n"
        "  __builtin_va_copy(copied, arguments);\n"
        "  box.value = __builtin_va_arg(copied, double);\n"
        "  __builtin_va_end(copied);\n"
        "  __builtin_va_end(arguments);\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 read_double_xor(u32 marker, ...) {\n"
        "  va_list arguments;\n"
        "  double_box box;\n"
        "  __builtin_va_start(arguments, marker);\n"
        "  box.value = __builtin_va_arg(arguments, double);\n"
        "  __builtin_va_end(arguments);\n"
        "  return box.words.low ^ box.words.high;\n"
        "}\n"
        "u32 relay_variadic(double value) {\n"
        "  return read_double_low(0u, value);\n"
        "}\n"
        "u32 relay_two_variadic(double first, double second) {\n"
        "  return read_second_double_low(0u, first, second);\n"
        "}\n"
        "u32 relay_variadic_indirect(variadic_callback callback,\n"
        "                            double value) {\n"
        "  return callback(0u, value);\n"
        "}\n"
        "u32 relay_open_direct(double value) {\n"
        "  return open_double_hash(value);\n"
        "}\n"
        "u32 promote_open_direct(float value) {\n"
        "  return open_double_hash(value);\n"
        "}\n"
        "u32 open_double_hash(double value) {\n"
        "  return double_bits_xor(value);\n"
        "}\n"
        "u32 relay_open_indirect(open_callback callback, double value) {\n"
        "  return callback(value);\n"
        "}\n"
        "u32 promote_variadic_direct(float value) {\n"
        "  return read_double_xor(0u, value);\n"
        "}\n"
        "u32 promote_variadic_indirect(variadic_callback callback,\n"
        "                              float value) {\n"
        "  return callback(0u, value);\n"
        "}\n"
        "u32 promote_open_indirect(open_callback callback, float value) {\n"
        "  return callback(value);\n"
        "}\n"
        "u32 discard_double(double value) {\n"
        "  (void)value;\n"
        "  return 0x6d3a9c51u;\n"
        "}\n"
        "float return_float(float value) { return value; }\n"
        "double return_double(double value) { return value; }\n"
        "u32 returned_float_bits(float value) {\n"
        "  float_box box;\n"
        "  box.value = return_float(value);\n"
        "  return box.bits;\n"
        "}\n"
        "u32 returned_double_low(double value) {\n"
        "  double_box box;\n"
        "  box.value = return_double(value);\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 returned_double_high(double value) {\n"
        "  double_box box;\n"
        "  box.value = return_double(value);\n"
        "  return box.words.high;\n"
        "}\n"
        "u32 nested_float_bits(float value) {\n"
        "  float_box box;\n"
        "  box.value = return_float(return_float(value));\n"
        "  return box.bits;\n"
        "}\n"
        "u32 nested_double_low(double value) {\n"
        "  double_box box;\n"
        "  box.value = return_double(return_double(value));\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 nested_double_high(double value) {\n"
        "  double_box box;\n"
        "  box.value = return_double(return_double(value));\n"
        "  return box.words.high;\n"
        "}\n"
        "u32 indirect_float_bits(float_callback callback, float value) {\n"
        "  float_box box;\n"
        "  box.value = callback(value);\n"
        "  return box.bits;\n"
        "}\n"
        "u32 indirect_double_low(double_callback callback, double value) {\n"
        "  double_box box;\n"
        "  box.value = callback(value);\n"
        "  return box.words.low;\n"
        "}\n"
        "u32 indirect_double_high(double_callback callback, double value) {\n"
        "  double_box box;\n"
        "  box.value = callback(value);\n"
        "  return box.words.high;\n"
        "}\n";
    static const char long_double_source_prefix[] =
        "typedef __builtin_va_list va_list;\n"
        "typedef void (*long_double_callback)(long double);\n"
        "typedef void (*long_double_open_callback)();\n"
        "typedef long double (*long_double_result_callback)(long double);\n"
        "long double long_double_file_zero;\n"
        "static long double long_double_explicit_zero = "
        "sizeof(float) - 4;\n"
        "static const long double long_double_file_one = (+1.0L);\n"
        "static long double long_double_file_precise = "
        "1.0000000000000000001L;\n"
        "static long double long_double_file_negative_zero = -0.0L;\n"
        "static long double long_double_file_positive_zero = +0.0L;\n"
        "void long_double_sink(long double value);\n"
        "void long_double_variadic_sink(int marker, ...);\n"
        "void long_double_open_sink();\n"
        "long double long_double_identity(long double value);\n"
        "double long_double_local(float narrow, double wide) {\n"
        "  long double left = (long double)narrow;\n"
        "  long double right = (long double)wide;\n"
        "  left = +left;\n"
        "  right = -right;\n"
        "  left = left + right;\n"
        "  right = left - right;\n"
        "  left = left * right;\n"
        "  right = left / right;\n"
        "  return (double)right;\n"
        "}\n"
        "double long_double_static_zero(void) {\n"
        "  static long double long_double_block_zero;\n"
        "  static long double long_double_block_explicit_zero = 0;\n"
        "  static long double long_double_block_maximum = "
        "18446744073709551615e0L;\n"
        "  static long double long_double_block_negative_one = -1.0L;\n"
        "  long_double_block_zero = long_double_file_zero;\n"
        "  long_double_block_explicit_zero = long_double_explicit_zero;\n"
        "  return (double)(long_double_block_zero +\n"
        "                  long_double_block_explicit_zero);\n"
        "}\n"
        "void long_double_fixed_calls(long double value,\n"
        "                             long_double_callback callback) {\n"
        "  long double copy = value;\n"
        "  long_double_sink(copy);\n"
        "  callback(copy);\n"
        "}\n"
        "void long_double_variadic_call(long double value) {\n"
        "  long_double_variadic_sink(7, value);\n"
        "}\n"
        "void long_double_variadic_read(int marker, ...) {\n"
        "  va_list arguments;\n"
        "  long double value;\n"
        "  __builtin_va_start(arguments, marker);\n"
        "  value = __builtin_va_arg(arguments, long double);\n"
        "  long_double_sink(value);\n"
        "  __builtin_va_end(arguments);\n"
        "}\n"
        "long double long_double_identity(long double value) {\n"
        "  return value;\n"
        "}\n"
        "long double long_double_literal_one(void) { return 1.0L; }\n"
        "long double long_double_literal_precise(void) {\n"
        "  return 1.0000000000000000001L;\n"
        "}\n"
        "long double long_double_literal_maximum(void) {\n"
        "  return 18446744073709551615e0L;\n"
        "}\n"
        "void long_double_open_calls(long double value,\n"
        "                            long_double_open_callback callback) {\n"
        "  long_double_open_sink(value);\n"
        "  callback(value);\n"
        "}\n"
        "double long_double_call_results(\n"
        "    long double value, long_double_result_callback callback) {\n"
        "  long double direct = long_double_identity(value);\n"
        "  long double indirect = callback(direct);\n"
        "  return (double)indirect;\n"
        "}\n";
    static const char long_double_source_suffix[] =
        "long double usual_schar_add(long double left, signed char right) "
        "{ return left + right; }\n"
        "long double usual_ushort_sub(unsigned short left, long double right) "
        "{ return left - right; }\n"
        "long double usual_int_mul(long double left, int right) "
        "{ return left * right; }\n"
        "long double usual_uwide_div(unsigned long long left, long double "
        "right) { return left / right; }\n"
        "int usual_uchar_equal(unsigned char left, long double right) "
        "{ return left == right; }\n"
        "int usual_long_short_less(long double left, short right) "
        "{ return left < right; }\n"
        "int usual_uint_greater(unsigned int left, long double right) "
        "{ return left > right; }\n"
        "int usual_long_wide_not_equal(long double left, long long right) "
        "{ return left != right; }\n"
        "long double usual_choose_schar(int condition, signed char left, "
        "long double right) { return condition ? left : right; }\n"
        "long double usual_choose_uint(int condition, long double left, "
        "unsigned int right) { return condition ? left : right; }\n"
        "long double usual_choose_wide(int condition, long long left, "
        "long double right) { return condition ? left : right; }\n"
        "long double usual_choose_uwide(int condition, long double left, "
        "unsigned long long right) { return condition ? left : right; }\n"
        "enum usual_object_tag { USUAL_OBJECT_NEGATIVE = -1, "
        "USUAL_OBJECT_POSITIVE = 5 };\n"
        "long double usual_bool_add(long double left, _Bool right) "
        "{ return left + right; }\n"
        "long double usual_char_sub(char left, long double right) "
        "{ return left - right; }\n"
        "long double usual_long_mul(long double left, long right) "
        "{ return left * right; }\n"
        "long double usual_ulong_div(unsigned long left, long double right) "
        "{ return left / right; }\n"
        "int usual_enum_equal(enum usual_object_tag left, long double right) "
        "{ return left == right; }\n";
    static const char long_double_aggregate_source[] =
        "struct long_double_record {\n"
        "  long double first;\n"
        "  unsigned int marker;\n"
        "  long double second;\n"
        "};\n"
        "long double long_double_file_array[2];\n"
        "static struct long_double_record long_double_file_record = {\n"
        "  0, 0, sizeof(float) - 4\n"
        "};\n"
        "static long double long_double_file_initialized_array[2] = {\n"
        "  +1.0L, -0.0L\n"
        "};\n"
        "static struct long_double_record "
        "long_double_file_initialized_record = {\n"
        "  1.0000000000000000001L, 7u, -1.0L\n"
        "};\n"
        "double long_double_static_aggregate_zero(void) {\n"
        "  static long double long_double_block_array[2];\n"
        "  static struct long_double_record long_double_block_record = {\n"
        "    0, 0, sizeof(float) - 4\n"
        "  };\n"
        "  static long double long_double_block_initialized_array[2] = {\n"
        "    18446744073709551615e0L, +0.0L\n"
        "  };\n"
        "  static struct long_double_record "
        "long_double_block_initialized_record = {\n"
        "    -0.0L, 9u, +1.0L\n"
        "  };\n"
        "  long_double_block_array[1] = long_double_file_array[0];\n"
        "  long_double_block_record.second =\n"
        "      long_double_file_record.first;\n"
        "  return (double)(long_double_block_array[1] +\n"
        "                  long_double_block_record.second +\n"
        "                  long_double_file_array[1] +\n"
        "                  long_double_file_record.second);\n"
        "}\n";
    static const char static_long_double_control_canonical_source[] =
        "static const int static_long_double_truth[7] = {\n"
        "  1, 1, 0, 0, 0, 0, 0\n"
        "};\n"
        "static const int static_long_double_comparisons[31] = {\n"
        "  1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 0, 1, 1,\n"
        "  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0,\n"
        "  0, 0, 1\n"
        "};\n"
        "static const int static_long_double_logic[6] = {\n"
        "  1, 0, 1, 1, 0, 1\n"
        "};\n"
        "static const long double static_long_double_choices[7] = {\n"
        "  +2.0L, -2.0L, 1.0000000000000000001L,\n"
        "  -0.0L, 1.5L, 3.0L, 18446744073709551615e0L\n"
        "};\n";
    char source[sizeof(source_prefix) + sizeof(source_suffix) - 1u];
    char long_double_source[sizeof(long_double_source_prefix) + sizeof(long_double_source_suffix) -
                            1u];
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_buffer_t *long_double_output = (ctool_buffer_t *)0;
    ctool_buffer_t *long_double_repeat_output = (ctool_buffer_t *)0;
    ctool_buffer_t *long_double_aggregate_output = (ctool_buffer_t *)0;
    ctool_buffer_t *long_double_aggregate_repeat_output = (ctool_buffer_t *)0;
    ctool_buffer_t *static_integer_conversion_output = (ctool_buffer_t *)0;
    ctool_buffer_t *static_integer_conversion_repeat_output = (ctool_buffer_t *)0;
    ctool_buffer_t *static_control_output = (ctool_buffer_t *)0;
    ctool_buffer_t *static_control_repeat_output = (ctool_buffer_t *)0;
    ctool_buffer_t *static_control_canonical_output = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t long_double_unit;
    ctool_c_translation_unit_t long_double_aggregate_unit;
    ctool_c_translation_unit_t static_integer_conversion_unit;
    ctool_c_translation_unit_t static_control_unit;
    ctool_c_translation_unit_t static_control_canonical_unit;
    ctool_c_translation_unit_t invalid_promotion_unit;
    ctool_c_translation_unit_t invalid_initializer_unit;
    ctool_c_translation_unit_t invalid_instruction_unit;
    ctool_c_translation_unit_t invalid_integer_initializer_unit;
    ctool_c_translation_unit_t invalid_static_integer_conversion_unit;
    ctool_c_expression_t *invalid_promotion_expressions = NULL;
    ctool_c_expression_t *invalid_instruction_expressions = NULL;
    ctool_c_initializer_t *invalid_initializers = NULL;
    ctool_c_initializer_t *invalid_integer_initializers = NULL;
    ctool_c_initializer_t *invalid_static_integer_conversion_initializers = NULL;
    ctool_c_type_node_t *invalid_static_integer_conversion_types = NULL;
    ctool_c_type_layout_t *invalid_static_integer_conversion_layouts = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_elf32_object_t long_double_object;
    ctool_elf32_object_t long_double_aggregate_object;
    ctool_elf32_object_t static_integer_conversion_object;
    ctool_elf32_object_t static_control_object;
    ctool_elf32_object_t static_control_canonical_object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    ctool_u32 promotion = CTOOL_C_AST_NONE;
    ctool_u32 long_double_literal_expression = CTOOL_C_AST_NONE;
    ctool_u32 invalid_promotion_target = CTOOL_C_TYPE_NONE;
    ctool_u32 long_double_file_one = CTOOL_C_AST_NONE;
    ctool_u32 long_double_file_zero = CTOOL_C_AST_NONE;
    ctool_u32 ordinary_integer_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_conversion_record_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_boolean_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_signed_short_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_unsigned_int_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_signed_enum_initializer = CTOOL_C_AST_NONE;
    ctool_u32 static_unsigned_enum_initializer = CTOOL_C_AST_NONE;
    ctool_u32 float_type = CTOOL_C_TYPE_NONE;
    ctool_u32 long_double_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_long_double_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_signed_short_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_unsigned_int_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_unsigned_int_declared_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_signed_enum_declared_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_signed_enum_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_unsigned_enum_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_signed_enum_compatible_declared_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_signed_enum_compatible_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_unsigned_enum_compatible_type = CTOOL_C_TYPE_NONE;
    ctool_u32 static_type_qualifiers = 0u;
    ctool_u32 index;
    int integer_initializer_validation_red = 0;
    int passed = 0;

    (void)memcpy(source, source_prefix, sizeof(source_prefix) - 1u);
    (void)memcpy(source + sizeof(source_prefix) - 1u, source_suffix, sizeof(source_suffix));
    (void)memcpy(long_double_source, long_double_source_prefix,
                 sizeof(long_double_source_prefix) - 1u);
    (void)memcpy(long_double_source + sizeof(long_double_source_prefix) - 1u,
                 long_double_source_suffix, sizeof(long_double_source_suffix));
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/floating-transport.c", source, CTOOL_TRUE, &unit) ||
        !obj_test_parse_source_mode(job, "/long-double-locals.c", long_double_source, CTOOL_TRUE,
                                    &long_double_unit) ||
        !obj_test_parse_source_mode(job, "/long-double-static-aggregates.c",
                                    long_double_aggregate_source, CTOOL_TRUE,
                                    &long_double_aggregate_unit) ||
        !obj_test_parse_source_mode(job, "/static-long-double-integer.c",
                                    cupidc_static_long_double_integer_source, CTOOL_TRUE,
                                    &static_integer_conversion_unit) ||
        !obj_test_parse_source_mode(job, "/static-long-double-control.c",
                                    cupidc_static_long_double_control_source, CTOOL_TRUE,
                                    &static_control_unit) ||
        !obj_test_parse_source_mode(job, "/static-long-double-control-canonical.c",
                                    static_long_double_control_canonical_source, CTOOL_TRUE,
                                    &static_control_canonical_unit) ||
        unit.function_definition_count != 43u) {
        (void)fprintf(stderr, "floating transport object setup failed\n");
        goto cleanup;
    }
    long_double_file_one = find_file_static_initializer(&long_double_unit, "long_double_file_one");
    long_double_file_zero =
        find_file_static_initializer(&long_double_unit, "long_double_file_zero");
    long_double_literal_expression =
        find_single_return_expression(&long_double_unit, "long_double_literal_one");
    if (long_double_file_one >= long_double_unit.initializer_count ||
        long_double_file_zero >= long_double_unit.initializer_count ||
        long_double_literal_expression >= long_double_unit.expression_count ||
        long_double_unit.expressions[long_double_literal_expression].kind !=
            CTOOL_C_EXPRESSION_FLOATING_CONSTANT ||
        long_double_unit.expressions[long_double_literal_expression].integer_bits !=
            0x8000000000000000ull ||
        long_double_unit.expressions[long_double_literal_expression].floating_high_bits !=
            0x3fffu ||
        long_double_unit.initializer_count == 0u ||
        sizeof(*invalid_initializers) > SIZE_MAX / (size_t)long_double_unit.initializer_count ||
        long_double_unit.expression_count == 0u ||
        sizeof(*invalid_instruction_expressions) >
            SIZE_MAX / (size_t)long_double_unit.expression_count) {
        goto cleanup;
    }
    invalid_instruction_expressions = (ctool_c_expression_t *)malloc(
        (size_t)long_double_unit.expression_count * sizeof(*invalid_instruction_expressions));
    invalid_initializers = (ctool_c_initializer_t *)malloc(
        (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    if (invalid_instruction_expressions == NULL || invalid_initializers == NULL) {
        goto cleanup;
    }
    invalid_instruction_unit = long_double_unit;
    invalid_instruction_unit.expressions = invalid_instruction_expressions;
    invalid_initializer_unit = long_double_unit;
    invalid_initializer_unit.initializers = invalid_initializers;
    for (index = 0u; index < long_double_aggregate_unit.graph.type_count; index++) {
        const ctool_c_type_node_t *type = &long_double_aggregate_unit.graph.types[index];
        if (type->qualifiers == 0u && type->kind == CTOOL_C_TYPE_FLOAT) {
            float_type = index;
        } else if (type->qualifiers == 0u && type->kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            long_double_type = index;
        }
    }
    for (index = 0u; index < long_double_aggregate_unit.initializer_count; index++) {
        const ctool_c_initializer_t *initializer = &long_double_aggregate_unit.initializers[index];
        if (initializer->kind == CTOOL_C_INITIALIZER_INTEGER &&
            initializer->type < long_double_aggregate_unit.graph.type_count &&
            long_double_aggregate_unit.graph.types[initializer->type].kind ==
                CTOOL_C_TYPE_UNSIGNED_INT &&
            initializer->integer_bits == 7ull) {
            ordinary_integer_initializer = index;
            break;
        }
    }
    if (float_type == CTOOL_C_TYPE_NONE || long_double_type == CTOOL_C_TYPE_NONE ||
        ordinary_integer_initializer >= long_double_aggregate_unit.initializer_count ||
        long_double_aggregate_unit.layout
                .types[long_double_aggregate_unit.initializers[ordinary_integer_initializer].type]
                .size != 4u ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].expression !=
            CTOOL_C_AST_NONE ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].floating_high_bits !=
            0u ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].string_bytes.data !=
            (const ctool_u8 *)0 ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].string_bytes.size !=
            0u ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].address_kind !=
            CTOOL_C_INITIALIZER_ADDRESS_NONE ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].address_reference !=
            CTOOL_C_AST_NONE ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].address_addend != 0 ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].first_element !=
            CTOOL_C_AST_NONE ||
        long_double_aggregate_unit.initializers[ordinary_integer_initializer].element_count != 0u ||
        sizeof(*invalid_integer_initializers) >
            SIZE_MAX / (size_t)long_double_aggregate_unit.initializer_count) {
        (void)fprintf(stderr, "ordinary INTEGER initializer fixture differs\n");
        goto cleanup;
    }
    invalid_integer_initializers =
        (ctool_c_initializer_t *)malloc((size_t)long_double_aggregate_unit.initializer_count *
                                        sizeof(*invalid_integer_initializers));
    if (invalid_integer_initializers == NULL) {
        goto cleanup;
    }
    invalid_integer_initializer_unit = long_double_aggregate_unit;
    invalid_integer_initializer_unit.initializers = invalid_integer_initializers;
    static_conversion_record_initializer = find_file_static_initializer(
        &static_integer_conversion_unit, "cupidc_static_long_double_to_integer_file");
    static_boolean_initializer = find_initializer_child_at(
        &static_integer_conversion_unit, static_conversion_record_initializer, 3u);
    static_signed_short_initializer = find_initializer_child_at(
        &static_integer_conversion_unit, static_conversion_record_initializer, 7u);
    static_unsigned_int_initializer = find_initializer_child_at(
        &static_integer_conversion_unit, static_conversion_record_initializer, 10u);
    static_unsigned_int_declared_type =
        static_unsigned_int_initializer < static_integer_conversion_unit.initializer_count
            ? static_integer_conversion_unit.initializers[static_unsigned_int_initializer].type
            : CTOOL_C_TYPE_NONE;
    static_signed_enum_initializer = find_initializer_child_at(
        &static_integer_conversion_unit, static_conversion_record_initializer, 17u);
    static_signed_enum_declared_type =
        static_signed_enum_initializer < static_integer_conversion_unit.initializer_count
            ? static_integer_conversion_unit.initializers[static_signed_enum_initializer].type
            : CTOOL_C_TYPE_NONE;
    static_unsigned_enum_initializer = find_initializer_child_at(
        &static_integer_conversion_unit, static_conversion_record_initializer, 18u);
    for (index = 0u; index < static_integer_conversion_unit.graph.type_count; index++) {
        const ctool_c_type_node_t *type = &static_integer_conversion_unit.graph.types[index];
        if (type->qualifiers == 0u && type->kind == CTOOL_C_TYPE_LONG_DOUBLE) {
            static_long_double_type = index;
            break;
        }
    }
    if (static_boolean_initializer >= static_integer_conversion_unit.initializer_count ||
        static_signed_short_initializer >= static_integer_conversion_unit.initializer_count ||
        static_unsigned_int_initializer >= static_integer_conversion_unit.initializer_count ||
        static_unsigned_int_declared_type >= static_integer_conversion_unit.graph.type_count ||
        static_signed_enum_declared_type >= static_integer_conversion_unit.graph.type_count ||
        static_signed_enum_initializer >= static_integer_conversion_unit.initializer_count ||
        static_unsigned_enum_initializer >= static_integer_conversion_unit.initializer_count ||
        static_integer_conversion_unit.initializer_count == 0u ||
        static_integer_conversion_unit.graph.type_count == 0u ||
        static_long_double_type == CTOOL_C_TYPE_NONE ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.initializers[static_boolean_initializer].type, &index,
            &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[index].kind != CTOOL_C_TYPE_BOOL ||
        static_integer_conversion_unit.initializers[static_boolean_initializer].kind !=
            CTOOL_C_INITIALIZER_INTEGER ||
        static_integer_conversion_unit.initializers[static_boolean_initializer].integer_bits !=
            1ull ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.initializers[static_signed_short_initializer].type,
            &static_signed_short_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_signed_short_type].kind !=
            CTOOL_C_TYPE_SIGNED_SHORT ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.initializers[static_unsigned_int_initializer].type,
            &static_unsigned_int_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_unsigned_int_type].kind !=
            CTOOL_C_TYPE_UNSIGNED_INT ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.initializers[static_signed_enum_initializer].type,
            &static_signed_enum_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_signed_enum_type].kind !=
            CTOOL_C_TYPE_ENUM ||
        (static_signed_enum_compatible_declared_type =
             static_integer_conversion_unit.graph.types[static_signed_enum_type].referenced_type) >=
            static_integer_conversion_unit.graph.type_count ||
        object_unwrapped_type(
            &static_integer_conversion_unit, static_signed_enum_compatible_declared_type,
            &static_signed_enum_compatible_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_signed_enum_compatible_type].kind !=
            CTOOL_C_TYPE_SIGNED_INT ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.initializers[static_unsigned_enum_initializer].type,
            &static_unsigned_enum_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_unsigned_enum_type].kind !=
            CTOOL_C_TYPE_ENUM ||
        object_unwrapped_type(
            &static_integer_conversion_unit,
            static_integer_conversion_unit.graph.types[static_unsigned_enum_type].referenced_type,
            &static_unsigned_enum_compatible_type, &static_type_qualifiers) == NULL ||
        static_integer_conversion_unit.graph.types[static_unsigned_enum_compatible_type].kind !=
            CTOOL_C_TYPE_UNSIGNED_LONG_LONG ||
        sizeof(*invalid_static_integer_conversion_initializers) >
            SIZE_MAX / (size_t)static_integer_conversion_unit.initializer_count ||
        sizeof(*invalid_static_integer_conversion_types) >
            SIZE_MAX / (size_t)static_integer_conversion_unit.graph.type_count ||
        sizeof(*invalid_static_integer_conversion_layouts) >
            SIZE_MAX / (size_t)static_integer_conversion_unit.layout.type_count) {
        (void)fprintf(stderr, "static INTEGER representation fixture differs\n");
        goto cleanup;
    }
    invalid_static_integer_conversion_initializers =
        (ctool_c_initializer_t *)malloc((size_t)static_integer_conversion_unit.initializer_count *
                                        sizeof(*invalid_static_integer_conversion_initializers));
    invalid_static_integer_conversion_types =
        (ctool_c_type_node_t *)malloc((size_t)static_integer_conversion_unit.graph.type_count *
                                      sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_layouts =
        (ctool_c_type_layout_t *)malloc((size_t)static_integer_conversion_unit.layout.type_count *
                                        sizeof(*invalid_static_integer_conversion_layouts));
    if (invalid_static_integer_conversion_initializers == NULL ||
        invalid_static_integer_conversion_types == NULL ||
        invalid_static_integer_conversion_layouts == NULL) {
        goto cleanup;
    }
    invalid_static_integer_conversion_unit = static_integer_conversion_unit;
    invalid_static_integer_conversion_unit.initializers =
        invalid_static_integer_conversion_initializers;
    invalid_static_integer_conversion_unit.graph.types = invalid_static_integer_conversion_types;
    invalid_static_integer_conversion_unit.layout.types = invalid_static_integer_conversion_layouts;
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        if (expression->kind == CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION &&
            expression->conversion == CTOOL_C_CONVERSION_FLOAT_PROMOTION) {
            promotion = index;
            break;
        }
    }
    for (index = 0u; index < unit.graph.type_count; index++) {
        if (unit.graph.types[index].qualifiers == 0u &&
            unit.graph.types[index].kind == CTOOL_C_TYPE_UNSIGNED_INT) {
            invalid_promotion_target = index;
            break;
        }
    }
    if (promotion == CTOOL_C_AST_NONE || invalid_promotion_target == CTOOL_C_TYPE_NONE ||
        unit.expressions[promotion].child_count != 1u ||
        unit.expressions[promotion].first_child >= unit.expression_child_count ||
        unit.expression_count == 0u ||
        sizeof(*invalid_promotion_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        (void)fprintf(stderr, "floating promotion object fixture differs\n");
        goto cleanup;
    }
    invalid_promotion_expressions = (ctool_c_expression_t *)malloc(
        (size_t)unit.expression_count * sizeof(*invalid_promotion_expressions));
    if (invalid_promotion_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_promotion_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_promotion_expressions));
    index = unit.expression_children[unit.expressions[promotion].first_child];
    if (index >= unit.expression_count) {
        goto cleanup;
    }
    invalid_promotion_expressions[promotion].type = invalid_promotion_target;
    invalid_promotion_unit = unit;
    invalid_promotion_unit.expressions = invalid_promotion_expressions;
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &long_double_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &long_double_repeat_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &long_double_aggregate_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &long_double_aggregate_repeat_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &static_integer_conversion_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &static_integer_conversion_repeat_output);
    }
    if (status == CTOOL_OK) {
        status =
            ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &static_control_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &static_control_repeat_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes,
                                       &static_control_canonical_output);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "floating transport buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first floating transport object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat floating transport object") ||
        !obj_test_expect_object_success_preserves_unit(job, &long_double_unit, long_double_output,
                                                       "long double local object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output, "repeat long double local object") ||
        !obj_test_expect_object_success_preserves_unit(job, &long_double_aggregate_unit,
                                                       long_double_aggregate_output,
                                                       "long double static aggregate object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_aggregate_unit, long_double_aggregate_repeat_output,
            "repeat long double static aggregate object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &static_integer_conversion_unit, static_integer_conversion_output,
            "static long double integer conversion object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &static_integer_conversion_unit, static_integer_conversion_repeat_output,
            "repeat static long double integer conversion object") ||
        !obj_test_expect_object_success_preserves_unit(job, &static_control_unit,
                                                       static_control_output,
                                                       "static long double control object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &static_control_unit, static_control_repeat_output,
            "repeat static long double control object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &static_control_canonical_unit, static_control_canonical_output,
            "canonical static long double control object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_promotion_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "floating promotion metadata at object boundary")) {
        goto cleanup;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(canonical_instruction_payloads) /
                                         sizeof(canonical_instruction_payloads[0]));
         index++) {
        const ctool_u64 significand = canonical_instruction_payloads[index].significand;
        (void)memcpy(invalid_instruction_expressions, long_double_unit.expressions,
                     (size_t)long_double_unit.expression_count *
                         sizeof(*invalid_instruction_expressions));
        invalid_instruction_expressions[long_double_literal_expression].integer_bits = significand;
        invalid_instruction_expressions[long_double_literal_expression].floating_high_bits =
            canonical_instruction_payloads[index].high_bits;
        if (ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
            !obj_test_expect_object_success_preserves_unit(
                job, &invalid_instruction_unit, long_double_repeat_output,
                canonical_instruction_payloads[index].name)) {
            goto cleanup;
        }
        object_source.path.text = ctool_string("/canonical-long-double-instruction.o");
        object_source.contents = ctool_buffer_view(long_double_repeat_output);
        (void)memset(&object, 0xa5, sizeof(object));
        status = ctool_elf32_read(job, &object_source, &object);
        if (!obj_test_check_status(status, CTOOL_OK, canonical_instruction_payloads[index].name) ||
            !validate_long_double_literal_function(
                job, &object, "long_double_literal_one", (ctool_u32)significand,
                (ctool_u32)(significand >> 32u), canonical_instruction_payloads[index].high_bits,
                0u)) {
            goto cleanup;
        }
    }
    for (index = 0u; index < (ctool_u32)(sizeof(rejected_instruction_payloads) /
                                         sizeof(rejected_instruction_payloads[0]));
         index++) {
        (void)memcpy(invalid_instruction_expressions, long_double_unit.expressions,
                     (size_t)long_double_unit.expression_count *
                         sizeof(*invalid_instruction_expressions));
        invalid_instruction_expressions[long_double_literal_expression].integer_bits =
            rejected_instruction_payloads[index].significand;
        invalid_instruction_expressions[long_double_literal_expression].floating_high_bits =
            rejected_instruction_payloads[index].high_bits;
        if (ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
            !obj_test_expect_object_failure_preserves_unit(
                job, &invalid_instruction_unit, failure, CTOOL_ERR_UNSUPPORTED,
                CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
                "CupidC IR lowering does not yet support this value type",
                rejected_instruction_payloads[index].name) ||
            ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
            !obj_test_expect_object_success_preserves_unit(
                job, &long_double_unit, long_double_repeat_output,
                "long double instruction rejection recovery")) {
            goto cleanup;
        }
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_zero].floating_high_bits = 1u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_initializer_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "nonfloating initializer high bits at object boundary") ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &long_double_unit,
                                                       long_double_repeat_output,
                                                       "nonfloating high-bit object recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_one].floating_high_bits = 0x7fffu;
    invalid_initializers[long_double_file_one].integer_bits = 0ull;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_initializer_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "long double pseudo-special at object boundary") ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output, "pseudo-special object recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_one].floating_high_bits = 0u;
    invalid_initializers[long_double_file_one].integer_bits = 1ull;
    if (ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &invalid_initializer_unit,
                                                       long_double_repeat_output,
                                                       "canonical long double subnormal object")) {
        goto cleanup;
    }
    object_source.path.text = ctool_string("/canonical-long-double-subnormal.o");
    object_source.contents = ctool_buffer_view(long_double_repeat_output);
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read canonical long double subnormal object") ||
        !long_double_symbol_payload_matches(obj_test_find_section(&object, ".rodata"),
                                            obj_test_find_symbol(&object, "long_double_file_one"),
                                            1ull, 0u) ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output,
            "canonical long double subnormal recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_one].floating_high_bits = 0u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_initializer_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "long double pseudo-denormal at object boundary") ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output, "pseudo-denormal object recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_one].integer_bits = 0x7fffffffffffffffull;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_initializer_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "missing long double explicit bit at object boundary") ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output, "explicit-bit object recovery")) {
        goto cleanup;
    }
    (void)memcpy(invalid_initializers, long_double_unit.initializers,
                 (size_t)long_double_unit.initializer_count * sizeof(*invalid_initializers));
    invalid_initializers[long_double_file_one].floating_high_bits |= 0x00010000u;
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &invalid_initializer_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "long double metadata above 16 bits at object boundary") ||
        ctool_buffer_rewind(long_double_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &long_double_unit, long_double_repeat_output, "high-metadata object recovery")) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(long_double_aggregate_output);
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].type = float_type;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with floating destination type",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].type = long_double_type;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with long double destination type",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].integer_bits |=
        0x0000000100000000ull;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with bits above its width",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].floating_high_bits = 1u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with floating high bits",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].expression = 0u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with expression metadata",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].string_bytes.data =
        forged_integer_string;
    invalid_integer_initializers[ordinary_integer_initializer].string_bytes.size =
        (ctool_u32)sizeof(forged_integer_string);
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with string metadata",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].address_kind =
        CTOOL_C_INITIALIZER_ADDRESS_BINDING;
    invalid_integer_initializers[ordinary_integer_initializer].address_reference = 0u;
    invalid_integer_initializers[ordinary_integer_initializer].address_addend = 1;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with address metadata",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_integer_initializers, long_double_aggregate_unit.initializers,
                 (size_t)long_double_aggregate_unit.initializer_count *
                     sizeof(*invalid_integer_initializers));
    invalid_integer_initializers[ordinary_integer_initializer].first_element = 0u;
    invalid_integer_initializers[ordinary_integer_initializer].element_count = 1u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_integer_initializer_unit, &long_double_aggregate_unit, failure,
            first_bytes, "ordinary INTEGER initializer with list metadata",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(static_integer_conversion_output);
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_initializers[static_boolean_initializer].integer_bits = 2ull;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "ordinary _Bool INTEGER initializer with noncanonical bits",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_types[static_signed_enum_type].referenced_type =
        static_long_double_type;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "signed enum INTEGER initializer with long double compatible type",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_types[static_signed_enum_type].referenced_type =
        static_unsigned_int_type;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "signed enum INTEGER initializer with unsigned compatible type",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_types[static_unsigned_enum_type].referenced_type =
        static_unsigned_int_type;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "wide enum INTEGER initializer with narrow compatible type",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    invalid_static_integer_conversion_types[static_unsigned_int_type].kind =
        CTOOL_C_TYPE_SIGNED_INT;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "primitive unsigned INTEGER initializer with signed type kind",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_initializers,
                 static_integer_conversion_unit.initializers,
                 (size_t)static_integer_conversion_unit.initializer_count *
                     sizeof(*invalid_static_integer_conversion_initializers));
    (void)memcpy(invalid_static_integer_conversion_types,
                 static_integer_conversion_unit.graph.types,
                 (size_t)static_integer_conversion_unit.graph.type_count *
                     sizeof(*invalid_static_integer_conversion_types));
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_unsigned_int_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "primitive unsigned INTEGER initializer with forged base alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_unsigned_int_declared_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "const unsigned INTEGER initializer with forged wrapper alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_signed_enum_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "signed enum INTEGER initializer with forged base alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_signed_enum_compatible_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "signed enum INTEGER initializer with forged compatible alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_unsigned_int_declared_type].alignment = 8u;
    invalid_static_integer_conversion_layouts[static_unsigned_int_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "primitive INTEGER chain with uniformly forged alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    (void)memcpy(invalid_static_integer_conversion_layouts,
                 static_integer_conversion_unit.layout.types,
                 (size_t)static_integer_conversion_unit.layout.type_count *
                     sizeof(*invalid_static_integer_conversion_layouts));
    invalid_static_integer_conversion_layouts[static_signed_enum_declared_type].alignment = 8u;
    invalid_static_integer_conversion_layouts[static_signed_enum_type].alignment = 8u;
    invalid_static_integer_conversion_layouts[static_signed_enum_compatible_declared_type]
        .alignment = 8u;
    invalid_static_integer_conversion_layouts[static_signed_enum_compatible_type].alignment = 8u;
    if (!obj_test_expect_integer_initializer_rejection_and_recovery(
            job, &invalid_static_integer_conversion_unit, &static_integer_conversion_unit, failure,
            first_bytes, "enum INTEGER chain with uniformly forged alignment",
            &integer_initializer_validation_red)) {
        goto cleanup;
    }
    if (integer_initializer_validation_red != 0) {
        (void)fprintf(stderr, "ordinary INTEGER initializer validation remains incomplete\n");
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating transport objects are not deterministic\n");
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(long_double_output);
    second_bytes = ctool_buffer_view(long_double_repeat_output);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "long double scalar objects are not deterministic\n");
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(long_double_aggregate_output);
    second_bytes = ctool_buffer_view(long_double_aggregate_repeat_output);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "long double aggregate objects are not deterministic\n");
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(static_integer_conversion_output);
    second_bytes = ctool_buffer_view(static_integer_conversion_repeat_output);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr,
                      "static long double integer conversion objects are not deterministic\n");
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(static_control_output);
    second_bytes = ctool_buffer_view(static_control_repeat_output);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "static long double control objects are not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(
            job, &static_control_unit, limited, CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT, NULL,
            "limited static long double control object") ||
        ctool_buffer_rewind(static_control_repeat_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &static_control_unit, static_control_repeat_output,
            "recovered static long double control object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(static_control_repeat_output);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "static long double control recovery changed the output\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/static-long-double-control.o");
    object_source.contents = second_bytes;
    (void)memset(&static_control_object, 0xa5, sizeof(static_control_object));
    status = ctool_elf32_read(job, &object_source, &static_control_object);
    if (!obj_test_check_status(status, CTOOL_OK, "read static long double control object") ||
        !validate_static_long_double_control_object(&static_control_unit, &static_control_object,
                                                    second_bytes)) {
        (void)fprintf(stderr, "static long double control object differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/static-long-double-control-canonical.o");
    object_source.contents = ctool_buffer_view(static_control_canonical_output);
    (void)memset(&static_control_canonical_object, 0xa5, sizeof(static_control_canonical_object));
    status = ctool_elf32_read(job, &object_source, &static_control_canonical_object);
    if (!obj_test_check_status(status, CTOOL_OK,
                               "read canonical static long double control object") ||
        !static_control_symbol_payloads_match(&static_control_object,
                                              &static_control_canonical_object)) {
        (void)fprintf(stderr, "canonical static long double control object differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/static-long-double-integer.o");
    first_bytes = ctool_buffer_view(static_integer_conversion_output);
    object_source.contents = first_bytes;
    (void)memset(&static_integer_conversion_object, 0xa5, sizeof(static_integer_conversion_object));
    status = ctool_elf32_read(job, &object_source, &static_integer_conversion_object);
    if (!obj_test_check_status(status, CTOOL_OK,
                               "read static long double integer conversion object") ||
        !validate_static_long_double_integer_object(
            &static_integer_conversion_unit, &static_integer_conversion_object, first_bytes)) {
        (void)fprintf(stderr, "static long double integer conversion object differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited floating transport object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered floating transport object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "floating transport recovery changed the output\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/floating-transport.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read floating transport object") ||
        !validate_floating_transport_object(job, &object)) {
        (void)fprintf(stderr, "floating transport object differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/long-double-locals.o");
    object_source.contents = ctool_buffer_view(long_double_output);
    (void)memset(&long_double_object, 0xa5, sizeof(long_double_object));
    status = ctool_elf32_read(job, &object_source, &long_double_object);
    if (!obj_test_check_status(status, CTOOL_OK, "read long double local object") ||
        !validate_long_double_local_object(job, &long_double_object) ||
        !validate_integer_long_double_usual_object(job, &long_double_object) ||
        !validate_long_double_literal_function(job, &long_double_object, "long_double_literal_one",
                                               0u, 0x80000000u, 0x3fffu, 0xb6e00f15u) ||
        !validate_long_double_literal_function(job, &long_double_object,
                                               "long_double_literal_precise", 1u, 0x80000000u,
                                               0x3fffu, 0x4e64f77eu) ||
        !validate_long_double_literal_function(job, &long_double_object,
                                               "long_double_literal_maximum", 0xffffffffu,
                                               0xffffffffu, 0x403eu, 0x4be471b9u) ||
        !validate_long_double_call_object(job, &long_double_object) ||
        !validate_long_double_static_object(&long_double_unit, &long_double_object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/long-double-static-aggregates.o");
    object_source.contents = ctool_buffer_view(long_double_aggregate_output);
    (void)memset(&long_double_aggregate_object, 0xa5, sizeof(long_double_aggregate_object));
    status = ctool_elf32_read(job, &object_source, &long_double_aggregate_object);
    if (!obj_test_check_status(status, CTOOL_OK, "read long double static aggregate object") ||
        !validate_long_double_static_aggregate_object(&long_double_aggregate_unit,
                                                      &long_double_aggregate_object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_static_integer_conversion_layouts);
    free(invalid_static_integer_conversion_types);
    free(invalid_static_integer_conversion_initializers);
    free(invalid_integer_initializers);
    free(invalid_initializers);
    free(invalid_instruction_expressions);
    free(invalid_promotion_expressions);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (long_double_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(long_double_output);
    }
    if (long_double_repeat_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(long_double_repeat_output);
    }
    if (long_double_aggregate_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(long_double_aggregate_output);
    }
    if (long_double_aggregate_repeat_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(long_double_aggregate_repeat_output);
    }
    if (static_integer_conversion_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(static_integer_conversion_output);
    }
    if (static_integer_conversion_repeat_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(static_integer_conversion_repeat_output);
    }
    if (static_control_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(static_control_output);
    }
    if (static_control_repeat_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(static_control_repeat_output);
    }
    if (static_control_canonical_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(static_control_canonical_output);
    }
    if (failure != (ctool_buffer_t *)0) {
        ctool_buffer_close(failure);
    }
    if (second != (ctool_buffer_t *)0) {
        ctool_buffer_close(second);
    }
    if (first != (ctool_buffer_t *)0) {
        ctool_buffer_close(first);
    }
    if (job != (ctool_job_t *)0) {
        ctool_job_close(job);
    }
    if (passed != 0) {
        (void)puts("floating-transport: ok");
        return 0;
    }
    return 1;
}
