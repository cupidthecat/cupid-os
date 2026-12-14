/**
 * @file wide_calls.cc
 * @brief Check wide integer calls, returns, mutations and variadic arguments.
 *
 * Check both halves of each value across the i386 calling convention.
 */

#include "contract.h"
#include "modes.h"
#include "machine.h"
#include "symbolic.h"

static const char active_x25519_wide_mutation_first[] = "    r1 += r0 >> 32; r0 &= 0xFFFFFFFFu;\n"
                                                        "    r2 += r1 >> 32; r1 &= 0xFFFFFFFFu;\n"
                                                        "    r3 += r2 >> 32; r2 &= 0xFFFFFFFFu;\n"
                                                        "    r4 += r3 >> 32; r3 &= 0xFFFFFFFFu;\n"
                                                        "    r5 += r4 >> 32; r4 &= 0xFFFFFFFFu;\n"
                                                        "    r6 += r5 >> 32; r5 &= 0xFFFFFFFFu;\n"
                                                        "    r7 += r6 >> 32; r6 &= 0xFFFFFFFFu;";

static const char active_x25519_wide_mutation_first_crlf[] =
    "    r1 += r0 >> 32; r0 &= 0xFFFFFFFFu;\r\n"
    "    r2 += r1 >> 32; r1 &= 0xFFFFFFFFu;\r\n"
    "    r3 += r2 >> 32; r2 &= 0xFFFFFFFFu;\r\n"
    "    r4 += r3 >> 32; r3 &= 0xFFFFFFFFu;\r\n"
    "    r5 += r4 >> 32; r4 &= 0xFFFFFFFFu;\r\n"
    "    r6 += r5 >> 32; r5 &= 0xFFFFFFFFu;\r\n"
    "    r7 += r6 >> 32; r6 &= 0xFFFFFFFFu;";

static const char active_x25519_wide_mutation_second[] = "    r0 += c * 19u;\n"
                                                         "    r1 += r0 >> 32; r0 &= 0xFFFFFFFFu;\n"
                                                         "    r2 += r1 >> 32; r1 &= 0xFFFFFFFFu;\n"
                                                         "    r3 += r2 >> 32; r2 &= 0xFFFFFFFFu;\n"
                                                         "    r4 += r3 >> 32; r3 &= 0xFFFFFFFFu;\n"
                                                         "    r5 += r4 >> 32; r4 &= 0xFFFFFFFFu;\n"
                                                         "    r6 += r5 >> 32; r5 &= 0xFFFFFFFFu;\n"
                                                         "    r7 += r6 >> 32; r6 &= 0xFFFFFFFFu;";

static const char active_x25519_wide_mutation_second_crlf[] =
    "    r0 += c * 19u;\r\n"
    "    r1 += r0 >> 32; r0 &= 0xFFFFFFFFu;\r\n"
    "    r2 += r1 >> 32; r1 &= 0xFFFFFFFFu;\r\n"
    "    r3 += r2 >> 32; r2 &= 0xFFFFFFFFu;\r\n"
    "    r4 += r3 >> 32; r3 &= 0xFFFFFFFFu;\r\n"
    "    r5 += r4 >> 32; r4 &= 0xFFFFFFFFu;\r\n"
    "    r6 += r5 >> 32; r5 &= 0xFFFFFFFFu;\r\n"
    "    r7 += r6 >> 32; r6 &= 0xFFFFFFFFu;";

static const char wide_return_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef enum { WIDE_I32, WIDE_I64 } wide_kind_t;\n"
    "static ctool_u32 integer_width(wide_kind_t kind) {\n"
    "  return kind == WIDE_I32 ? 32u : 64u;\n"
    "}\n"
    "static ctool_u64 integer_mask(wide_kind_t kind) {\n"
    "  return integer_width(kind) == 32u ? 0xffffffffull\n"
    "                                    : 0xffffffffffffffffull;\n"
    "}\n"
    "ctool_u64 wide_literal(void) { return 0x1122334455667788ull; }\n"
    "ctool_u64 direct_relay(wide_kind_t kind) {\n"
    "  return integer_mask(kind);\n"
    "}\n"
    "ctool_u64 indirect_relay(wide_kind_t kind) {\n"
    "  ctool_u64 (*callback)(wide_kind_t) = integer_mask;\n"
    "  return callback(kind);\n"
    "}\n"
    "void discard_mask(void) { integer_mask(WIDE_I32); }\n";

static const char wide_parameter_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef __builtin_va_list va_list;\n"
    "typedef ctool_u64 (*wide_callback_t)(ctool_u32, ctool_u64,\n"
    "                                     ctool_u32, ctool_u64);\n"
    "ctool_u64 pass_wide(ctool_u64 value) { return value; }\n"
    "ctool_u64 choose_wide(ctool_u32 choose_second, ctool_u64 first,\n"
    "                       ctool_u32 marker, ctool_u64 second) {\n"
    "  (void)marker;\n"
    "  return choose_second ? second : first;\n"
    "}\n"
    "ctool_u64 call_wide(ctool_u64 value) { return pass_wide(value); }\n"
    "ctool_u64 call_mixed(ctool_u64 first, ctool_u64 second) {\n"
    "  return choose_wide(1u, first, 0xa5a5a5a5u, second);\n"
    "}\n"
    "ctool_u64 call_indirect(ctool_u32 choose_second, ctool_u64 first,\n"
    "                         ctool_u64 second) {\n"
    "  wide_callback_t callback = choose_wide;\n"
    "  return callback(choose_second, first, 0x5a5a5a5au, second);\n"
    "}\n"
    "ctool_u64 variadic_named(ctool_u64 value, ...) { return value; }\n"
    "ctool_u64 call_variadic_named(ctool_u64 value) {\n"
    "  return variadic_named(value, 0x13579bdfu);\n"
    "}\n"
    "ctool_u32 read_after_wide(ctool_u64 value, ...) {\n"
    "  va_list arguments;\n"
    "  ctool_u32 next;\n"
    "  __builtin_va_start(arguments, value);\n"
    "  next = __builtin_va_arg(arguments, ctool_u32);\n"
    "  __builtin_va_end(arguments);\n"
    "  return next;\n"
    "}\n"
    "ctool_u32 call_read_after_wide(ctool_u64 value) {\n"
    "  return read_after_wide(value, 0x13579bdfu);\n"
    "}\n";

static const char wide_variadic_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "typedef __builtin_va_list va_list;\n"
    "typedef enum wide_value {\n"
    "  WIDE_VALUE = 0x123456789abcdef0ull\n"
    "} wide_enum;\n"
    "typedef ctool_i64 (*signed_variadic_callback_t)(ctool_u32, ...);\n"
    "typedef ctool_u64 (*unprototyped_callback_t)();\n"
    "ctool_u64 read_unsigned(ctool_u32 marker, ...) {\n"
    "  va_list arguments;\n"
    "  ctool_u32 first;\n"
    "  ctool_u64 middle;\n"
    "  ctool_u32 last;\n"
    "  __builtin_va_start(arguments, marker);\n"
    "  first = __builtin_va_arg(arguments, ctool_u32);\n"
    "  middle = __builtin_va_arg(arguments, ctool_u64);\n"
    "  last = __builtin_va_arg(arguments, ctool_u32);\n"
    "  __builtin_va_end(arguments);\n"
    "  return middle ^ ((ctool_u64)first << 32u) ^ (ctool_u64)last;\n"
    "}\n"
    "ctool_i64 read_signed(ctool_u32 marker, ...) {\n"
    "  va_list arguments;\n"
    "  ctool_u32 first;\n"
    "  ctool_i64 middle;\n"
    "  ctool_u32 last;\n"
    "  __builtin_va_start(arguments, marker);\n"
    "  first = __builtin_va_arg(arguments, ctool_u32);\n"
    "  middle = __builtin_va_arg(arguments, ctool_i64);\n"
    "  last = __builtin_va_arg(arguments, ctool_u32);\n"
    "  __builtin_va_end(arguments);\n"
    "  return middle + (ctool_i64)first - (ctool_i64)last;\n"
    "}\n"
    "wide_enum read_enum(ctool_u32 marker, ...) {\n"
    "  va_list arguments;\n"
    "  wide_enum value;\n"
    "  __builtin_va_start(arguments, marker);\n"
    "  value = __builtin_va_arg(arguments, wide_enum);\n"
    "  __builtin_va_end(arguments);\n"
    "  return value;\n"
    "}\n"
    "ctool_u64 read_successive(ctool_u32 marker, ...) {\n"
    "  va_list arguments;\n"
    "  va_list copy;\n"
    "  ctool_u64 copied_first;\n"
    "  ctool_u64 original_first;\n"
    "  ctool_u64 original_second;\n"
    "  __builtin_va_start(arguments, marker);\n"
    "  __builtin_va_copy(copy, arguments);\n"
    "  copied_first = __builtin_va_arg(copy, ctool_u64);\n"
    "  original_first = __builtin_va_arg(arguments, ctool_u64);\n"
    "  original_second = __builtin_va_arg(arguments, ctool_u64);\n"
    "  __builtin_va_end(copy);\n"
    "  __builtin_va_end(arguments);\n"
    "  return copied_first + original_first + original_second;\n"
    "}\n"
    "ctool_u64 call_direct_variadic(void) {\n"
    "  return read_unsigned(0x01020304u, 0x11111111u,\n"
    "                       0x2222222233333333ull, 0x44444444u);\n"
    "}\n"
    "ctool_i64 call_indirect_variadic(\n"
    "    signed_variadic_callback_t callback) {\n"
    "  return callback(0xa5a5a5a5u, 5u, -4294967296ll, 3u);\n"
    "}\n"
    "wide_enum call_wide_enum(wide_enum value) {\n"
    "  return read_enum(0u, value);\n"
    "}\n"
    "ctool_u64 call_direct_unprototyped(void) {\n"
    "  extern ctool_u64 accept_unprototyped();\n"
    "  return accept_unprototyped(0xaaaaaaaau,\n"
    "                              0x123456789abcdef0ull,\n"
    "                              0x0f0f0f0fu);\n"
    "}\n"
    "ctool_u64 call_indirect_unprototyped(\n"
    "    unprototyped_callback_t callback) {\n"
    "  return callback(0x01020304u, 0x1122334455667788ull,\n"
    "                  0x99aabbccu);\n"
    "}\n"
    "ctool_u64 accept_unprototyped(ctool_u32 first, ctool_u64 middle,\n"
    "                               ctool_u32 last) {\n"
    "  return middle ^ ((ctool_u64)first << 32u) ^ (ctool_u64)last;\n"
    "}\n"
    "ctool_u64 call_successive_wide(void) {\n"
    "  return read_successive(0u, 0x0000000100000002ull,\n"
    "                         0x0000000300000004ull);\n"
    "}\n"
    "ctool_u64 call_nested_wide(void) {\n"
    "  return read_unsigned(0x01020304u, 0x11111111u,\n"
    "                       read_successive(\n"
    "                           0u, 0x0000000100000002ull,\n"
    "                           0x0000000300000004ull),\n"
    "                       0x44444444u);\n"
    "}\n";

static const char wide_conversion_object_source[] =
    "typedef signed char ctool_i8;\n"
    "typedef unsigned char ctool_u8;\n"
    "typedef short ctool_i16;\n"
    "typedef unsigned short ctool_u16;\n"
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "ctool_u64 widen_unsigned(ctool_u32 value) { return value; }\n"
    "ctool_i64 widen_signed(int value) { return value; }\n"
    "ctool_u64 widen_byte(ctool_u8 value) { return value; }\n"
    "ctool_i64 widen_word(ctool_i16 value) { return value; }\n"
    "ctool_i64 cast_signed_byte(ctool_i8 value) {\n"
    "  return (ctool_i64)value;\n"
    "}\n"
    "ctool_u64 cast_unsigned_word(ctool_u16 value) {\n"
    "  return (ctool_u64)value;\n"
    "}\n"
    "ctool_i64 retype_assignment(ctool_u64 value) { return value; }\n"
    "ctool_u32 narrow_unsigned(ctool_u64 value) {\n"
    "  return (ctool_u32)value;\n"
    "}\n"
    "ctool_u8 narrow_byte(ctool_u64 value) { return (ctool_u8)value; }\n"
    "ctool_u16 narrow_word(ctool_u64 value) { return (ctool_u16)value; }\n"
    "ctool_u16 narrow_assignment(ctool_u64 value) { return value; }\n"
    "ctool_i8 narrow_signed(ctool_i64 value) { return (ctool_i8)value; }\n"
    "ctool_i16 narrow_signed_word(ctool_i64 value) {\n"
    "  return (ctool_i16)value;\n"
    "}\n"
    "_Bool narrow_bool(ctool_u64 value) { return (_Bool)value; }\n";

static const char wide_operation_object_source[] =
    "typedef unsigned char ctool_u8;\n"
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "#define PP_IF_SIGN_BIT 0x8000000000000000ull\n"
    "enum wide_enum { WIDE_ENUM_NEGATIVE = -1,\n"
    "                 WIDE_ENUM_LARGE = 0xffffffffu };\n"
    "ctool_u64 shift_left(ctool_u64 value, ctool_u32 count) {\n"
    "  return value << count;\n"
    "}\n"
    "ctool_u64 shift_right_unsigned(ctool_u64 value, ctool_u32 count) {\n"
    "  return value >> count;\n"
    "}\n"
    "ctool_i64 shift_right_signed(ctool_i64 value, ctool_u32 count) {\n"
    "  return value >> count;\n"
    "}\n"
    "ctool_u64 bitwise_and(ctool_u64 left, ctool_u64 right) {\n"
    "  return left & right;\n"
    "}\n"
    "ctool_u64 bitwise_mixed(ctool_i64 left, ctool_u64 right) {\n"
    "  return left & right;\n"
    "}\n"
    "ctool_u64 bitwise_enum(enum wide_enum left, ctool_u64 right) {\n"
    "  return left & right;\n"
    "}\n"
    "ctool_u64 bitwise_or(ctool_u64 left, ctool_u64 right) {\n"
    "  return left | right;\n"
    "}\n"
    "ctool_u64 bitwise_xor(ctool_u64 left, ctool_u64 right) {\n"
    "  return left ^ right;\n"
    "}\n"
    "ctool_u64 add_unsigned(ctool_u64 left, ctool_u64 right) {\n"
    "  return left + right;\n"
    "}\n"
    "ctool_i64 add_signed(ctool_i64 left, ctool_i64 right) {\n"
    "  return left + right;\n"
    "}\n"
    "ctool_u64 subtract_unsigned(ctool_u64 left, ctool_u64 right) {\n"
    "  return left - right;\n"
    "}\n"
    "ctool_i64 subtract_signed(ctool_i64 left, ctool_i64 right) {\n"
    "  return left - right;\n"
    "}\n"
    "ctool_u64 chained_add_subtract(ctool_u64 left, ctool_u64 right) {\n"
    "  return (left + right) - left;\n"
    "}\n"
    "ctool_u64 plus_unsigned(ctool_u64 value) { return +value; }\n"
    "ctool_i64 plus_signed(ctool_i64 value) { return +value; }\n"
    "ctool_u64 negate_unsigned(ctool_u64 value) { return -value; }\n"
    "ctool_i64 negate_signed(ctool_i64 value) { return -value; }\n"
    "ctool_u64 not_unsigned(ctool_u64 value) { return ~value; }\n"
    "ctool_i64 not_signed(ctool_i64 value) { return ~value; }\n"
    "ctool_u64 negate_twice_unsigned(ctool_u64 value) {\n"
    "  return -(-value);\n"
    "}\n"
    "ctool_i64 not_twice_signed(ctool_i64 value) {\n"
    "  return ~(~value);\n"
    "}\n"
    "ctool_u64 negate_then_add_unsigned(ctool_u64 value) {\n"
    "  return -value + value;\n"
    "}\n"
    "ctool_u64 not_then_xor_unsigned(ctool_u64 value) {\n"
    "  return (~value) ^ value;\n"
    "}\n"
    "ctool_u8 extract_byte(ctool_u64 value, ctool_u32 index) {\n"
    "  return (ctool_u8)((value >> (index * 8u)) & 0xffu);\n"
    "}\n"
    "static ctool_u64 pp_if_signed_magnitude(ctool_u64 bits) {\n"
    "  return (bits & PP_IF_SIGN_BIT) != 0ull ? (~bits) + 1ull : bits;\n"
    "}\n";

static const char wide_count_operation_object_source[] =
    "typedef unsigned long long ctool_u64;\n"
    "ctool_u64 shift_wide_count(ctool_u64 value, ctool_u64 count) {\n"
    "  return value << count;\n"
    "}\n";

static const char wide_mutation_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef long long ctool_i64;\n"
    "ctool_u64 multiply_assign(ctool_u64 input, ctool_u32 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value *= right;\n"
    "}\n"
    "ctool_i64 divide_assign(ctool_i64 input, ctool_i64 right) {\n"
    "  ctool_i64 value = input;\n"
    "  return value /= right;\n"
    "}\n"
    "ctool_i64 remainder_assign(ctool_i64 input, ctool_i64 right) {\n"
    "  ctool_i64 value = input;\n"
    "  return value %= right;\n"
    "}\n"
    "ctool_i64 mixed_add_assign(ctool_i64 input, ctool_u64 right) {\n"
    "  ctool_i64 value = input;\n"
    "  return value += right;\n"
    "}\n"
    "ctool_u64 subtract_assign(ctool_u64 input, ctool_u64 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value -= right;\n"
    "}\n"
    "ctool_u64 shift_left_assign(ctool_u64 input, ctool_u32 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value <<= right;\n"
    "}\n"
    "ctool_i64 shift_right_assign(ctool_i64 input, ctool_u32 right) {\n"
    "  ctool_i64 value = input;\n"
    "  return value >>= right;\n"
    "}\n"
    "ctool_u64 and_assign(ctool_u64 input, ctool_u64 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value &= right;\n"
    "}\n"
    "ctool_u64 xor_assign(ctool_u64 input, ctool_u64 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value ^= right;\n"
    "}\n"
    "ctool_u64 or_assign(ctool_u64 input, ctool_u64 right) {\n"
    "  ctool_u64 value = input;\n"
    "  return value |= right;\n"
    "}\n"
    "ctool_u64 prefix_increment(ctool_u64 input) {\n"
    "  ctool_u64 value = input;\n"
    "  return ++value;\n"
    "}\n"
    "ctool_i64 prefix_decrement(ctool_i64 input) {\n"
    "  ctool_i64 value = input;\n"
    "  return --value;\n"
    "}\n"
    "ctool_u64 postfix_increment(ctool_u64 input) {\n"
    "  ctool_u64 value = input;\n"
    "  return value++;\n"
    "}\n"
    "ctool_i64 postfix_decrement(ctool_i64 input) {\n"
    "  ctool_i64 value = input;\n"
    "  return value--;\n"
    "}\n"
    "ctool_u64 postfix_snapshot(ctool_u64 input) {\n"
    "  ctool_u64 value = input;\n"
    "  ctool_u64 old = value++;\n"
    "  return old + value;\n"
    "}\n"
    "ctool_u64 indexed_postfix_once(void) {\n"
    "  ctool_u64 values[2] = {9ull, 77ull};\n"
    "  ctool_u32 index = 0u;\n"
    "  ctool_u64 old = values[index++]++;\n"
    "  return old + index;\n"
    "}\n"
    "ctool_u64 volatile_prefix_increment(volatile ctool_u64 *value) {\n"
    "  return ++*value;\n"
    "}\n";

static const char wide_atomic_mutation_object_source[] =
    "typedef unsigned long long ctool_u64;\n"
    "_Atomic ctool_u64 state;\n"
    "ctool_u64 atomic_prefix_increment(void) { return ++state; }\n";

static const char narrow_destination_wide_mutation_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "ctool_u32 narrow_add_assign(ctool_u32 value, ctool_u64 right) {\n"
    "  return value += right;\n"
    "}\n";

static const char bit_field_wide_mutation_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "struct flags { ctool_u32 value : 3; };\n"
    "ctool_u32 bit_field_add_assign(struct flags *state,\n"
    "                               ctool_u64 right) {\n"
    "  return state->value += right;\n"
    "}\n";

static const char bit_field_wide_shift_left_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "struct flags { ctool_u32 value : 3; };\n"
    "ctool_u32 bit_field_shift_left(struct flags *state,\n"
    "                                 ctool_u64 count) {\n"
    "  return state->value <<= count;\n"
    "}\n";

static const char bit_field_wide_shift_right_object_source[] =
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "struct flags { ctool_u32 value : 3; };\n"
    "ctool_u32 bit_field_shift_right(struct flags *state,\n"
    "                                  ctool_u64 count) {\n"
    "  return state->value >>= count;\n"
    "}\n";

static const char active_wide_helper_object_source[] =
    "typedef unsigned char ctool_u8;\n"
    "typedef unsigned int ctool_u32;\n"
    "typedef unsigned long long ctool_u64;\n"
    "typedef int ctool_status_t;\n"
    "typedef struct ctool_buffer ctool_buffer_t;\n"
    "typedef struct { const ctool_u8 *data; ctool_u32 size; } ctool_bytes_t;\n"
    "ctool_bytes_t ctool_bytes(const void *data, ctool_u32 size);\n"
    "ctool_status_t ctool_buffer_append(ctool_buffer_t *buffer,\n"
    "                                    ctool_bytes_t bytes);\n"
    "ctool_status_t ctool_buffer_patch(ctool_buffer_t *buffer,\n"
    "                                   ctool_u32 offset,\n"
    "                                   const ctool_u8 *bytes,\n"
    "                                   ctool_u32 count);\n"
    "ctool_status_t ctool_buffer_put_le64(ctool_buffer_t *buffer, "
    "ctool_u64 value) {\n"
    "  ctool_u8 bytes[8];\n"
    "  ctool_u32 index;\n"
    "  for (index = 0; index < 8u; index++) {\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\n"
    "  }\n"
    "  return ctool_buffer_append(buffer, ctool_bytes(bytes, 8u));\n"
    "}\n"
    "ctool_status_t ctool_buffer_patch_le64(ctool_buffer_t *buffer,\n"
    "                                       ctool_u32 offset, "
    "ctool_u64 value) {\n"
    "  ctool_u8 bytes[8];\n"
    "  ctool_u32 index;\n"
    "  for (index = 0; index < 8u; index++) {\n"
    "    bytes[index] = (ctool_u8)((value >> (index * 8u)) & 0xffu);\n"
    "  }\n"
    "  return ctool_buffer_patch(buffer, offset, bytes, 8u);\n"
    "}\n";

static int validate_wide_return_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *integer_width = obj_test_find_symbol(object, "integer_width");
    const ctool_elf32_symbol_t *integer_mask = obj_test_find_symbol(object, "integer_mask");
    const ctool_elf32_symbol_t *wide_literal = obj_test_find_symbol(object, "wide_literal");
    const ctool_elf32_symbol_t *direct_relay = obj_test_find_symbol(object, "direct_relay");
    const ctool_elf32_symbol_t *indirect_relay = obj_test_find_symbol(object, "indirect_relay");
    const ctool_elf32_symbol_t *discard_mask = obj_test_find_symbol(object, "discard_mask");
    const ctool_elf32_section_t *rel_text = obj_test_find_section(object, ".rel.text");
    ctool_u32 pc_relative_relocations = 0u;
    ctool_u32 absolute_relocations = 0u;
    ctool_u32 index;
    ctool_u32 low;
    ctool_u32 high;
    if (text == NULL || rel_text == NULL || text->contents.size != 399u ||
        structure_text_fingerprint(text->contents) != 0x8a7a467fu || text->relocation_first != 0u ||
        text->relocation_count != 4u || object->relocation_count != 4u ||
        object->relocations == NULL || object->symbol_count != 7u || object->symbols == NULL) {
        (void)fprintf(stderr, "wide object inventory differs\n");
        return 0;
    }
    for (index = 0u; index < object->relocation_count; index++) {
        const ctool_elf32_relocation_t *relocation = &object->relocations[index];
        if (relocation->relocation_section_file_index != rel_text->file_index ||
            relocation->target_section_file_index != text->file_index ||
            relocation->addend_known != CTOOL_TRUE) {
            return 0;
        }
        if (relocation->type == CTOOL_ELF32_R_386_PC32 && relocation->addend == -4) {
            pc_relative_relocations++;
        } else if (relocation->type == CTOOL_ELF32_R_386_32 && relocation->addend == 0) {
            absolute_relocations++;
        } else {
            return 0;
        }
    }
    if (pc_relative_relocations != 3u || absolute_relocations != 1u ||
        !wide_function_symbol_is_valid(object, text, integer_width) ||
        !wide_function_symbol_is_valid(object, text, integer_mask) ||
        !wide_function_symbol_is_valid(object, text, wide_literal) ||
        !wide_function_symbol_is_valid(object, text, direct_relay) ||
        !wide_function_symbol_is_valid(object, text, indirect_relay) ||
        !wide_function_symbol_is_valid(object, text, discard_mask) ||
        !validate_wide_snapshot_function(job, text, integer_mask, 4u, 0u, 1u, 0, "integer_mask") ||
        !validate_wide_snapshot_function(job, text, wide_literal, 2u, 0u, 1u, 1, "wide_literal") ||
        !validate_wide_snapshot_function(job, text, direct_relay, 1u, 1u, 1u, 0, "direct_relay") ||
        !validate_wide_snapshot_function(job, text, indirect_relay, 1u, 1u, 1u, 0,
                                         "indirect_relay") ||
        !validate_wide_snapshot_function(job, text, discard_mask, 1u, 1u, 0u, 0, "discard_mask") ||
        !wide_oracle_execute(job, object, text, integer_mask, 0u, &low, &high) ||
        low != 0xffffffffu || high != 0u ||
        !wide_oracle_execute(job, object, text, integer_mask, 1u, &low, &high) ||
        low != 0xffffffffu || high != 0xffffffffu ||
        !wide_oracle_execute(job, object, text, wide_literal, 0u, &low, &high) ||
        low != 0x55667788u || high != 0x11223344u ||
        !wide_oracle_execute(job, object, text, direct_relay, 0u, &low, &high) ||
        low != 0xffffffffu || high != 0u ||
        !wide_oracle_execute(job, object, text, direct_relay, 1u, &low, &high) ||
        low != 0xffffffffu || high != 0xffffffffu ||
        !wide_oracle_execute(job, object, text, indirect_relay, 0u, &low, &high) ||
        low != 0xffffffffu || high != 0u ||
        !wide_oracle_execute(job, object, text, indirect_relay, 1u, &low, &high) ||
        low != 0xffffffffu || high != 0xffffffffu ||
        !validate_call_alignment_function(job, text, integer_mask, 1u, 0u, 1u, 1u, 0u,
                                          "integer_mask alignment") ||
        !validate_call_alignment_function(job, text, direct_relay, 1u, 0u, 0u, 0u, 0u,
                                          "direct_relay alignment") ||
        !validate_call_alignment_function(job, text, indirect_relay, 1u, 0u, 0u, 0u, 0u,
                                          "indirect_relay alignment") ||
        !validate_call_alignment_function(job, text, discard_mask, 1u, 0u, 0u, 0u, 0u,
                                          "discard_mask alignment")) {
        return 0;
    }
    return 1;
}

static int validate_wide_conversion_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_u32 widen_unsigned_arguments[] = {0x89abcdefu};
    const ctool_u32 widen_signed_arguments[] = {0x80000001u};
    const ctool_u32 widen_byte_arguments[] = {0x000000ffu};
    const ctool_u32 widen_word_arguments[] = {0xffff8001u};
    const ctool_u32 cast_signed_byte_arguments[] = {0xffffff80u};
    const ctool_u32 cast_unsigned_word_arguments[] = {0x0000ffffu};
    const ctool_u32 retype_assignment_arguments[] = {0x89abcdefu, 0x81234567u};
    const ctool_u32 narrow_unsigned_arguments[] = {0x89abcdefu, 0x81234567u};
    const ctool_u32 narrow_byte_arguments[] = {0x123400ffu, 0x81234567u};
    const ctool_u32 narrow_word_arguments[] = {0x1234ffffu, 0x81234567u};
    const ctool_u32 narrow_assignment_arguments[] = {0x12348001u, 0x81234567u};
    const ctool_u32 narrow_signed_arguments[] = {0x00000080u, 0xffffffffu};
    const ctool_u32 narrow_signed_word_arguments[] = {0x00008000u, 0xffffffffu};
    const ctool_u32 bool_zero_arguments[] = {0u, 0u};
    const ctool_u32 bool_low_arguments[] = {1u, 0u};
    const ctool_u32 bool_high_arguments[] = {0u, 1u};
    if (job == NULL || object == NULL || text == NULL || text->contents.data == NULL ||
        text->contents.size == 0u || object->relocation_count != 0u ||
        text->relocation_count != 0u) {
        (void)fprintf(stderr, "wide conversion object inventory differs\n");
        return 0;
    }
    return expect_wide_oracle_result(job, object, text, "widen_unsigned", widen_unsigned_arguments,
                                     1u, 0x89abcdefu, 0u, "unsigned wide conversion") &&
           expect_wide_oracle_result(job, object, text, "widen_signed", widen_signed_arguments, 1u,
                                     0x80000001u, 0xffffffffu, "signed wide conversion") &&
           expect_wide_oracle_result(job, object, text, "widen_byte", widen_byte_arguments, 1u,
                                     0x000000ffu, 0u, "unsigned byte widening") &&
           expect_wide_oracle_result(job, object, text, "widen_word", widen_word_arguments, 1u,
                                     0xffff8001u, 0xffffffffu, "signed word widening") &&
           expect_wide_oracle_result(job, object, text, "cast_signed_byte",
                                     cast_signed_byte_arguments, 1u, 0xffffff80u, 0xffffffffu,
                                     "explicit signed byte widening") &&
           expect_wide_oracle_result(job, object, text, "cast_unsigned_word",
                                     cast_unsigned_word_arguments, 1u, 0x0000ffffu, 0u,
                                     "explicit unsigned word widening") &&
           expect_wide_oracle_result(job, object, text, "retype_assignment",
                                     retype_assignment_arguments, 2u, 0x89abcdefu, 0x81234567u,
                                     "wide assignment retyping") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_unsigned",
                                         narrow_unsigned_arguments, 2u, 0x89abcdefu,
                                         "unsigned word narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_byte", narrow_byte_arguments,
                                         2u, 0x000000ffu, "unsigned byte narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_word", narrow_word_arguments,
                                         2u, 0x0000ffffu, "unsigned short narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_assignment",
                                         narrow_assignment_arguments, 2u, 0x00008001u,
                                         "implicit unsigned short narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_signed",
                                         narrow_signed_arguments, 2u, 0xffffff80u,
                                         "signed byte narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_signed_word",
                                         narrow_signed_word_arguments, 2u, 0xffff8000u,
                                         "signed short narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_bool", bool_zero_arguments, 2u,
                                         0u, "zero Boolean narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_bool", bool_low_arguments, 2u,
                                         1u, "low-word Boolean narrowing") &&
           expect_wide_oracle_low_result(job, object, text, "narrow_bool", bool_high_arguments, 2u,
                                         1u, "high-word Boolean narrowing");
}

static int validate_wide_mutation_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    static const struct {
        const char *name;
        ctool_u32 size;
        ctool_u32 copies;
        ctool_u32 zeroes;
    } expected[] = {{"multiply_assign", 223u, 4u, 0u},
                    {"divide_assign", 490u, 5u, 0u},
                    {"remainder_assign", 490u, 5u, 0u},
                    {"mixed_add_assign", 188u, 5u, 0u},
                    {"subtract_assign", 188u, 5u, 0u},
                    {"shift_left_assign", 179u, 4u, 0u},
                    {"shift_right_assign", 179u, 4u, 0u},
                    {"and_assign", 188u, 5u, 0u},
                    {"xor_assign", 188u, 5u, 0u},
                    {"or_assign", 188u, 5u, 0u},
                    {"prefix_increment", 186u, 4u, 0u},
                    {"prefix_decrement", 186u, 4u, 0u},
                    {"postfix_increment", 254u, 4u, 0u},
                    {"postfix_decrement", 254u, 4u, 0u},
                    {"postfix_snapshot", 368u, 7u, 0u},
                    {"indexed_postfix_once", 502u, 6u, 1u},
                    {"volatile_prefix_increment", 139u, 2u, 0u}};

    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    ctool_u32 mnemonic_counts[CTOOL_X86_MN_COUNT];
    ctool_u32 expected_offset = 0u;
    ctool_u32 cursor = 0u;
    ctool_u32 index;
    ctool_u32 fingerprint;
    if (job == (ctool_job_t *)0 || object == (const ctool_elf32_object_t *)0 ||
        text == (const ctool_elf32_section_t *)0 || text->contents.data == (const ctool_u8 *)0 ||
        text->contents.size == 0u || object->symbol_count != 18u ||
        object->relocation_count != 0u || text->relocation_count != 0u) {
        (void)fprintf(stderr, "wide mutation object inventory differs\n");
        return 0;
    }
    (void)memset(mnemonic_counts, 0, sizeof(mnemonic_counts));
    for (index = 0u; index < (ctool_u32)(sizeof(expected) / sizeof(expected[0])); index++) {
        const ctool_elf32_symbol_t *symbol = obj_test_find_symbol(object, expected[index].name);
        if (!wide_function_symbol_is_valid(object, text, symbol) ||
            symbol->binding != CTOOL_ELF32_BIND_GLOBAL || symbol->value != expected_offset ||
            symbol->size != expected[index].size ||
            !validate_wide_value_function(job, text, symbol, expected[index].copies,
                                          expected[index].zeroes)) {
            (void)fprintf(stderr, "wide mutation function %s differs\n", expected[index].name);
            return 0;
        }
        expected_offset += symbol->size;
    }
    if (expected_offset != text->contents.size) {
        (void)fprintf(stderr, "wide mutation function coverage differs\n");
        return 0;
    }
    while (cursor < text->contents.size) {
        ctool_x86_decoded_t decoded;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + cursor, text->contents.size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u || decoded.instruction.mnemonic <= CTOOL_X86_MN_INVALID ||
            decoded.instruction.mnemonic >= CTOOL_X86_MN_COUNT) {
            (void)fprintf(stderr, "wide mutation decode failed at %u\n", (unsigned int)cursor);
            return 0;
        }
        mnemonic_counts[decoded.instruction.mnemonic]++;
        cursor += decoded.consumed;
    }
    fingerprint = structure_text_fingerprint(text->contents);
    if (text->contents.size != 4390u || fingerprint != 0xbff92a50u ||
        mnemonic_counts[CTOOL_X86_MN_MOVSB] != 78u || mnemonic_counts[CTOOL_X86_MN_CLD] != 79u ||
        mnemonic_counts[CTOOL_X86_MN_MUL] != 1u || mnemonic_counts[CTOOL_X86_MN_IMUL] != 3u ||
        mnemonic_counts[CTOOL_X86_MN_ADD] != 14u || mnemonic_counts[CTOOL_X86_MN_ADC] != 9u ||
        mnemonic_counts[CTOOL_X86_MN_SUB] != 34u || mnemonic_counts[CTOOL_X86_MN_SBB] != 14u ||
        mnemonic_counts[CTOOL_X86_MN_SHL] != 5u || mnemonic_counts[CTOOL_X86_MN_SHR] != 0u ||
        mnemonic_counts[CTOOL_X86_MN_SAR] != 7u || mnemonic_counts[CTOOL_X86_MN_RCL] != 9u ||
        mnemonic_counts[CTOOL_X86_MN_RCR] != 1u || mnemonic_counts[CTOOL_X86_MN_AND] != 4u ||
        mnemonic_counts[CTOOL_X86_MN_XOR] != 21u || mnemonic_counts[CTOOL_X86_MN_OR] != 2u ||
        mnemonic_counts[CTOOL_X86_MN_STOSB] != 1u || mnemonic_counts[CTOOL_X86_MN_RET] != 17u ||
        mnemonic_counts[CTOOL_X86_MN_CALL] != 0u || mnemonic_counts[CTOOL_X86_MN_DIV] != 0u ||
        mnemonic_counts[CTOOL_X86_MN_IDIV] != 0u) {
        (void)fprintf(stderr,
                      "wide mutation inventory: text=%u fingerprint=%08x "
                      "movsb=%u cld=%u mul=%u imul=%u add=%u adc=%u sub=%u sbb=%u "
                      "shl=%u shr=%u sar=%u rcl=%u rcr=%u and=%u xor=%u or=%u "
                      "stosb=%u ret=%u call=%u div=%u idiv=%u\n",
                      (unsigned int)text->contents.size, (unsigned int)fingerprint,
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_MOVSB],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CLD],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_MUL],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_IMUL],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_ADD],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_ADC],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_SUB],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_SBB],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_SHL],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_SHR],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_SAR],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_RCL],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_RCR],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_AND],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_XOR],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_OR],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_STOSB],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_RET],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_CALL],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_DIV],
                      (unsigned int)mnemonic_counts[CTOOL_X86_MN_IDIV]);
        return 0;
    }
    return 1;
}

static int validate_wide_mutation_execution(ctool_job_t *job, const ctool_elf32_object_t *object) {
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_u32 multiply_arguments[] = {3u, 2u, 5u};
    const ctool_u32 signed_arguments[] = {0xffffff9cu, 0xffffffffu, 7u, 0u};
    const ctool_u32 mixed_arguments[] = {40u, 0u, 2u, 0u};
    const ctool_u32 subtract_arguments[] = {0u, 2u, 1u, 0u};
    const ctool_u32 shift_left_arguments[] = {0x80000001u, 1u, 4u};
    const ctool_u32 shift_right_arguments[] = {0u, 0xfffffffeu, 2u};
    const ctool_u32 and_arguments[] = {0xaaaa5555u, 0xf0f0f0f0u, 0x00ff00ffu, 0x0ff00ff0u};
    const ctool_u32 bitwise_arguments[] = {0x55667788u, 0x11223344u, 0x00ff00ffu, 0xff00ff00u};
    const ctool_u32 increment_arguments[] = {0xffffffffu, 0xffffffffu};
    const ctool_u32 decrement_arguments[] = {5u, 0u};
    const ctool_u32 signed_postfix_arguments[] = {0xfffffffbu, 0xffffffffu};
    const ctool_u32 snapshot_arguments[] = {0xffffffffu, 1u};
    const ctool_u32 volatile_arguments[] = {128u};
    if (text == (const ctool_elf32_section_t *)0) {
        return 0;
    }
    return expect_wide_oracle_result(job, object, text, "multiply_assign", multiply_arguments, 3u,
                                     15u, 10u, "wide multiply assignment") &&
                   expect_wide_oracle_result(job, object, text, "divide_assign", signed_arguments,
                                             4u, 0xfffffff2u, 0xffffffffu,
                                             "wide signed divide assignment") &&
                   expect_wide_oracle_result(job, object, text, "remainder_assign",
                                             signed_arguments, 4u, 0xfffffffeu, 0xffffffffu,
                                             "wide signed remainder assignment") &&
                   expect_wide_oracle_result(job, object, text, "mixed_add_assign", mixed_arguments,
                                             4u, 42u, 0u, "wide mixed addition assignment") &&
                   expect_wide_oracle_result(job, object, text, "subtract_assign",
                                             subtract_arguments, 4u, 0xffffffffu, 1u,
                                             "wide subtraction assignment") &&
                   expect_wide_oracle_result(job, object, text, "shift_left_assign",
                                             shift_left_arguments, 3u, 0x00000010u, 0x00000018u,
                                             "wide left shift assignment") &&
                   expect_wide_oracle_result(job, object, text, "shift_right_assign",
                                             shift_right_arguments, 3u, 0x80000000u, 0xffffffffu,
                                             "wide signed right shift assignment") &&
                   expect_wide_oracle_result(job, object, text, "and_assign", and_arguments, 4u,
                                             0x00aa0055u, 0x00f000f0u, "wide AND assignment") &&
                   expect_wide_oracle_result(job, object, text, "xor_assign", bitwise_arguments, 4u,
                                             0x55997777u, 0xee22cc44u, "wide XOR assignment") &&
                   expect_wide_oracle_result(job, object, text, "or_assign", bitwise_arguments, 4u,
                                             0x55ff77ffu, 0xff22ff44u, "wide OR assignment") &&
                   expect_wide_oracle_result(job, object, text, "prefix_increment",
                                             increment_arguments, 2u, 0u, 0u,
                                             "wide unsigned prefix increment") &&
                   expect_wide_oracle_result(job, object, text, "prefix_decrement",
                                             decrement_arguments, 2u, 4u, 0u,
                                             "wide signed prefix decrement") &&
                   expect_wide_oracle_result(job, object, text, "postfix_increment",
                                             increment_arguments, 2u, 0xffffffffu, 0xffffffffu,
                                             "wide unsigned postfix increment") &&
                   expect_wide_oracle_result(job, object, text, "postfix_decrement",
                                             signed_postfix_arguments, 2u, 0xfffffffbu, 0xffffffffu,
                                             "wide signed postfix decrement") &&
                   expect_wide_oracle_result(job, object, text, "postfix_snapshot",
                                             snapshot_arguments, 2u, 0xffffffffu, 3u,
                                             "wide postfix snapshot preservation") &&
                   expect_wide_oracle_result(job, object, text, "indexed_postfix_once", NULL, 0u,
                                             10u, 0u, "wide postfix designator evaluation") &&
                   expect_wide_oracle_result(job, object, text, "volatile_prefix_increment",
                                             volatile_arguments, 1u, 1u, 0u,
                                             "wide volatile prefix increment")
               ? 1
               : 0;
}

int run_wide_mutation_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t atomic_unit;
    ctool_c_translation_unit_t narrow_destination_unit;
    ctool_c_translation_unit_t bit_field_unit;
    ctool_c_translation_unit_t bit_field_shift_left_unit;
    ctool_c_translation_unit_t bit_field_shift_right_unit;
    ctool_c_translation_unit_t invalid_computation_unit;
    ctool_c_translation_unit_t invalid_operation_unit;
    ctool_c_expression_t *invalid_computation_expressions = NULL;
    ctool_c_expression_t *invalid_operation_expressions = NULL;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_u32 compound_expression = CTOOL_C_AST_NONE;
    ctool_u32 narrow_type = CTOOL_C_TYPE_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;

    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&atomic_unit, 0, sizeof(atomic_unit));
    (void)memset(&narrow_destination_unit, 0, sizeof(narrow_destination_unit));
    (void)memset(&bit_field_unit, 0, sizeof(bit_field_unit));
    (void)memset(&bit_field_shift_left_unit, 0, sizeof(bit_field_shift_left_unit));
    (void)memset(&bit_field_shift_right_unit, 0, sizeof(bit_field_shift_right_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_source_contains(
            job, "/kernel/crypto/x25519.cc", "load active X25519 mutation source",
            "the first active X25519 wide mutation chain changed",
            active_x25519_wide_mutation_first, active_x25519_wide_mutation_first_crlf) ||
        !obj_test_active_source_contains(
            job, "/kernel/crypto/x25519.cc", "load active X25519 mutation source",
            "the second active X25519 wide mutation chain changed",
            active_x25519_wide_mutation_second, active_x25519_wide_mutation_second_crlf) ||
        !obj_test_parse_source(job, "/wide-mutation-object.c", wide_mutation_object_source,
                               &unit) ||
        !obj_test_parse_source(job, "/wide-atomic-mutation-object.c",
                               wide_atomic_mutation_object_source, &atomic_unit) ||
        !obj_test_parse_source(job, "/narrow-destination-wide-mutation-object.c",
                               narrow_destination_wide_mutation_object_source,
                               &narrow_destination_unit) ||
        !obj_test_parse_source(job, "/bit-field-wide-mutation-object.c",
                               bit_field_wide_mutation_object_source, &bit_field_unit) ||
        !obj_test_parse_source(job, "/bit-field-wide-shift-left-object.c",
                               bit_field_wide_shift_left_object_source,
                               &bit_field_shift_left_unit) ||
        !obj_test_parse_source(job, "/bit-field-wide-shift-right-object.c",
                               bit_field_wide_shift_right_object_source,
                               &bit_field_shift_right_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &unit.expressions[index];
        if (compound_expression == CTOOL_C_AST_NONE &&
            expression->kind == CTOOL_C_EXPRESSION_ASSIGNMENT &&
            expression->operation == CTOOL_C_EXPRESSION_OPERATOR_MULTIPLY_ASSIGN &&
            expression->computation_type < unit.layout.type_count &&
            unit.layout.types[expression->computation_type].is_integer == CTOOL_TRUE &&
            unit.layout.types[expression->computation_type].size == 8u) {
            compound_expression = index;
        }
    }
    for (index = 0u; index < unit.graph.type_count; index++) {
        if (index < unit.layout.type_count &&
            unit.graph.types[index].kind == CTOOL_C_TYPE_UNSIGNED_INT &&
            unit.layout.types[index].is_integer == CTOOL_TRUE &&
            unit.layout.types[index].size == 4u) {
            narrow_type = index;
            break;
        }
    }
    if (compound_expression == CTOOL_C_AST_NONE || narrow_type == CTOOL_C_TYPE_NONE ||
        unit.expression_count == 0u ||
        sizeof(*invalid_computation_expressions) > SIZE_MAX / (size_t)unit.expression_count) {
        (void)fprintf(stderr, "wide mutation fixture metadata differs\n");
        goto cleanup;
    }
    invalid_computation_expressions = (ctool_c_expression_t *)malloc(
        (size_t)unit.expression_count * sizeof(*invalid_computation_expressions));
    invalid_operation_expressions = (ctool_c_expression_t *)malloc(
        (size_t)unit.expression_count * sizeof(*invalid_operation_expressions));
    if (invalid_computation_expressions == NULL || invalid_operation_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_computation_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_computation_expressions));
    invalid_computation_expressions[compound_expression].computation_type = narrow_type;
    invalid_computation_unit = unit;
    invalid_computation_unit.expressions = invalid_computation_expressions;
    (void)memcpy(invalid_operation_expressions, unit.expressions,
                 (size_t)unit.expression_count * sizeof(*invalid_operation_expressions));
    invalid_operation_expressions[compound_expression].operation = CTOOL_C_EXPRESSION_OPERATOR_NONE;
    invalid_operation_unit = unit;
    invalid_operation_unit.expressions = invalid_operation_expressions;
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
    if (!obj_test_check_status(status, CTOOL_OK, "wide mutation object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first, "wide mutation object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide mutation object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != 5252u || first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0 ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_computation_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide mutation narrow computation metadata") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_operation_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide mutation missing operation metadata") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &atomic_unit, failure, CTOOL_ERR_UNSUPPORTED, CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "atomic wide mutation object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &narrow_destination_unit, failure,
            "narrow destination with wide mutation computation") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(
            job, &bit_field_unit, failure,
            "bit-field destination with wide mutation computation") ||
        ctool_buffer_rewind(failure, 0u) != CTOOL_OK ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &bit_field_shift_left_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "bit-field left shift with a wide count") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &bit_field_shift_right_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type",
            "bit-field right shift with a wide count") ||
        !obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited wide mutation object") ||
        ctool_buffer_rewind(first, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "recovered wide mutation object")) {
        (void)fprintf(stderr, "wide mutation object transaction differs: %u bytes\n",
                      (unsigned int)first_bytes.size);
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide mutation objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-mutation-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide mutation object") ||
        !validate_wide_mutation_object(job, &object) ||
        !validate_wide_mutation_execution(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_operation_expressions);
    free(invalid_computation_expressions);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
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
        (void)puts("wide-mutations: ok");
        return 0;
    }
    return 1;
}

static int validate_wide_variadic_call_kind(ctool_job_t *job, const ctool_elf32_section_t *text,
                                            const ctool_elf32_symbol_t *function,
                                            ctool_bool indirect, ctool_u32 expected_calls,
                                            const char *context) {
    ctool_u32 cursor = 0u;
    ctool_u32 calls = 0u;
    if (job == NULL || text == NULL || function == NULL || context == NULL ||
        (indirect != CTOOL_FALSE && indirect != CTOOL_TRUE) || function->size == 0u ||
        function->value > text->contents.size ||
        function->size > text->contents.size - function->value) {
        return 0;
    }
    while (cursor < function->size) {
        ctool_x86_decoded_t decoded;
        const ctool_x86_instruction_t *instruction;
        ctool_bytes_t remaining =
            ctool_bytes(text->contents.data + function->value + cursor, function->size - cursor);
        ctool_status_t status;
        (void)memset(&decoded, 0xa5, sizeof(decoded));
        status = ctool_x86_decode(job, CTOOL_X86_MODE_32, remaining, 0u, &decoded);
        if (status != CTOOL_OK || decoded.kind != CTOOL_X86_DECODE_KNOWN ||
            decoded.consumed == 0u) {
            (void)fprintf(stderr, "%s: call decode failed at %u\n", context, (unsigned int)cursor);
            return 0;
        }
        instruction = &decoded.instruction;
        if (instruction->mnemonic == CTOOL_X86_MN_CALL) {
            calls++;
            if (instruction->operand_count != 1u ||
                (indirect == CTOOL_TRUE &&
                 instruction->operands[0].kind == CTOOL_X86_OPERAND_RELATIVE) ||
                (indirect == CTOOL_FALSE &&
                 instruction->operands[0].kind != CTOOL_X86_OPERAND_RELATIVE)) {
                (void)fprintf(stderr, "%s: call target kind differs\n", context);
                return 0;
            }
        }
        cursor += decoded.consumed;
    }
    if (cursor != function->size || calls != expected_calls) {
        (void)fprintf(stderr, "%s: expected %u calls, found %u\n", context,
                      (unsigned int)expected_calls, (unsigned int)calls);
        return 0;
    }
    return 1;
}

static int validate_wide_variadic_object(ctool_job_t *job, const ctool_elf32_object_t *object) {
    typedef struct {
        const char *name;
        ctool_bool indirect;
        ctool_u32 calls;
    } wide_variadic_call_case_t;

    static const wide_variadic_call_case_t call_cases[] = {
        {"call_direct_variadic", CTOOL_FALSE, 1u},
        {"call_indirect_variadic", CTOOL_TRUE, 1u},
        {"call_wide_enum", CTOOL_FALSE, 1u},
        {"call_direct_unprototyped", CTOOL_FALSE, 1u},
        {"call_indirect_unprototyped", CTOOL_TRUE, 1u},
        {"call_successive_wide", CTOOL_FALSE, 1u},
        {"call_nested_wide", CTOOL_FALSE, 2u}};
    const ctool_elf32_section_t *text = obj_test_find_section(object, ".text");
    const ctool_elf32_symbol_t *read_unsigned = obj_test_find_symbol(object, "read_unsigned");
    const ctool_elf32_symbol_t *read_signed = obj_test_find_symbol(object, "read_signed");
    const ctool_elf32_symbol_t *read_enum = obj_test_find_symbol(object, "read_enum");
    const ctool_elf32_symbol_t *read_successive = obj_test_find_symbol(object, "read_successive");
    const ctool_elf32_symbol_t *accept_unprototyped =
        obj_test_find_symbol(object, "accept_unprototyped");
    ctool_u32 indirect_variadic_arguments[1];
    ctool_u32 indirect_unprototyped_arguments[1];
    ctool_u32 wide_enum_arguments[2];
    ctool_u32 index;
    if (text == NULL || text->contents.data == NULL ||
        !wide_function_symbol_is_valid(object, text, read_unsigned) ||
        !wide_function_symbol_is_valid(object, text, read_signed) ||
        !wide_function_symbol_is_valid(object, text, read_enum) ||
        !wide_function_symbol_is_valid(object, text, read_successive) ||
        !wide_function_symbol_is_valid(object, text, accept_unprototyped)) {
        (void)fprintf(stderr, "wide variadic callee symbols differ\n");
        return 0;
    }
    for (index = 0u; index < (ctool_u32)(sizeof(call_cases) / sizeof(call_cases[0])); index++) {
        const ctool_elf32_symbol_t *function = obj_test_find_symbol(object, call_cases[index].name);
        if (!wide_function_symbol_is_valid(object, text, function) ||
            !validate_call_alignment_function(job, text, function, call_cases[index].calls, 0u, 0u,
                                              0u, 0u, call_cases[index].name) ||
            !validate_wide_variadic_call_kind(job, text, function, call_cases[index].indirect,
                                              call_cases[index].calls, call_cases[index].name)) {
            return 0;
        }
    }
    indirect_variadic_arguments[0] = read_signed->value;
    indirect_unprototyped_arguments[0] = accept_unprototyped->value;
    wide_enum_arguments[0] = 0x9abcdef0u;
    wide_enum_arguments[1] = 0x12345678u;
    return expect_wide_oracle_result(job, object, text, "call_direct_variadic", NULL, 0u,
                                     0x77777777u, 0x33333333u, "direct wide variadic call") &&
                   expect_wide_oracle_result(job, object, text, "call_indirect_variadic",
                                             indirect_variadic_arguments, 1u, 0x00000002u,
                                             0xffffffffu, "indirect signed wide variadic call") &&
                   expect_wide_oracle_result(job, object, text, "call_wide_enum",
                                             wide_enum_arguments, 2u, 0x9abcdef0u, 0x12345678u,
                                             "wide enum variadic argument") &&
                   expect_wide_oracle_result(job, object, text, "call_direct_unprototyped", NULL,
                                             0u, 0x95b3d1ffu, 0xb89efcd2u,
                                             "direct wide unprototyped call") &&
                   expect_wide_oracle_result(job, object, text, "call_indirect_unprototyped",
                                             indirect_unprototyped_arguments, 1u, 0xcccccc44u,
                                             0x10203040u, "indirect wide unprototyped call") &&
                   expect_wide_oracle_result(job, object, text, "call_successive_wide", NULL, 0u,
                                             0x00000008u, 0x00000005u,
                                             "copied and successive wide variadic arguments") &&
                   expect_wide_oracle_result(job, object, text, "call_nested_wide", NULL, 0u,
                                             0x4444444cu, 0x11111114u, "nested wide variadic calls")
               ? 1
               : 0;
}

int run_wide_variadic_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_parse_source_mode(job, "/wide-variadics.c", wide_variadic_object_source,
                                    CTOOL_TRUE, &unit) ||
        unit.function_definition_count != 12u) {
        (void)fprintf(stderr, "wide variadic object setup failed\n");
        goto cleanup;
    }
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide variadic object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first wide variadic object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide variadic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide variadic objects are not deterministic\n");
        goto cleanup;
    }
    if (!obj_test_expect_object_failure_preserves_unit(job, &unit, limited, CTOOL_ERR_LIMIT,
                                                       CTOOL_C_EMIT_DIAG_LIMIT, NULL,
                                                       "limited wide variadic object") ||
        ctool_buffer_rewind(second, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "recovered wide variadic object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide variadic object recovery changed the output\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-variadics.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide variadic object") ||
        !validate_wide_variadic_object(job, &object)) {
        (void)fprintf(stderr, "wide variadic object differs\n");
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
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
        (void)puts("wide-variadics: ok");
        return 0;
    }
    return 1;
}

int run_wide_return_object(const char *host_root) {
    ctool_host_adapter_t adapter;
    ctool_job_config_t config;
    ctool_job_t *job = (ctool_job_t *)0;
    ctool_buffer_t *first = (ctool_buffer_t *)0;
    ctool_buffer_t *second = (ctool_buffer_t *)0;
    ctool_buffer_t *parameter_output = (ctool_buffer_t *)0;
    ctool_buffer_t *parameter_repeat = (ctool_buffer_t *)0;
    ctool_buffer_t *conversion_output = (ctool_buffer_t *)0;
    ctool_buffer_t *conversion_repeat = (ctool_buffer_t *)0;
    ctool_buffer_t *operation_output = (ctool_buffer_t *)0;
    ctool_buffer_t *operation_repeat = (ctool_buffer_t *)0;
    ctool_buffer_t *active_helper_output = (ctool_buffer_t *)0;
    ctool_buffer_t *active_helper_repeat = (ctool_buffer_t *)0;
    ctool_buffer_t *failure = (ctool_buffer_t *)0;
    ctool_buffer_t *limited = (ctool_buffer_t *)0;
    ctool_c_translation_unit_t unit;
    ctool_c_translation_unit_t parameter_unit;
    ctool_c_translation_unit_t conversion_unit;
    ctool_c_translation_unit_t invalid_conversion_unit;
    ctool_c_translation_unit_t invalid_reverse_conversion_unit;
    ctool_c_translation_unit_t operation_unit;
    ctool_c_translation_unit_t invalid_promotion_unit;
    ctool_c_translation_unit_t wide_count_operation_unit;
    ctool_c_translation_unit_t active_helper_unit;
    ctool_source_t object_source;
    ctool_elf32_object_t object;
    ctool_bytes_t first_bytes;
    ctool_bytes_t second_bytes;
    ctool_bytes_t parameter_bytes;
    ctool_bytes_t parameter_repeat_bytes;
    ctool_bytes_t conversion_bytes;
    ctool_bytes_t conversion_repeat_bytes;
    ctool_bytes_t operation_bytes;
    ctool_bytes_t operation_repeat_bytes;
    ctool_bytes_t active_helper_bytes;
    ctool_bytes_t active_helper_repeat_bytes;
    ctool_c_expression_t *invalid_conversion_expressions = NULL;
    ctool_c_expression_t *invalid_reverse_conversion_expressions = NULL;
    ctool_c_expression_t *invalid_promotion_expressions = NULL;
    ctool_u32 narrowing_conversion = CTOOL_C_AST_NONE;
    ctool_u32 reverse_conversion = CTOOL_C_AST_NONE;
    ctool_u32 wide_enum_promotion = CTOOL_C_AST_NONE;
    ctool_u32 unsigned_wide_type = CTOOL_C_TYPE_NONE;
    ctool_u32 index;
    ctool_status_t status;
    int passed = 0;
    (void)memset(&unit, 0, sizeof(unit));
    (void)memset(&parameter_unit, 0, sizeof(parameter_unit));
    (void)memset(&conversion_unit, 0, sizeof(conversion_unit));
    (void)memset(&operation_unit, 0, sizeof(operation_unit));
    (void)memset(&wide_count_operation_unit, 0, sizeof(wide_count_operation_unit));
    (void)memset(&active_helper_unit, 0, sizeof(active_helper_unit));
    if (!obj_test_open_job(host_root, &adapter, &config, &job) ||
        !obj_test_active_object_sources_are_unchanged(job) ||
        !obj_test_parse_source(job, "/wide-return-object.c", wide_return_object_source, &unit) ||
        !obj_test_parse_source_mode(job, "/wide-parameter-object.c", wide_parameter_object_source,
                                    CTOOL_TRUE, &parameter_unit) ||
        !obj_test_parse_source(job, "/wide-conversion-object.c", wide_conversion_object_source,
                               &conversion_unit) ||
        !obj_test_parse_source_mode(job, "/wide-operation-object.c", wide_operation_object_source,
                                    CTOOL_TRUE, &operation_unit) ||
        !obj_test_parse_source(job, "/wide-count-operation-object.c",
                               wide_count_operation_object_source, &wide_count_operation_unit) ||
        !obj_test_parse_source(job, "/active-wide-helper-object.c",
                               active_wide_helper_object_source, &active_helper_unit)) {
        goto cleanup;
    }
    for (index = 0u; index < conversion_unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &conversion_unit.expressions[index];
        ctool_u32 child;
        if (expression->kind != CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION ||
            expression->conversion != CTOOL_C_CONVERSION_ASSIGNMENT ||
            expression->child_count != 1u ||
            expression->first_child >= conversion_unit.expression_child_count) {
            continue;
        }
        child = conversion_unit.expression_children[expression->first_child];
        if (child >= conversion_unit.expression_count ||
            expression->type >= conversion_unit.layout.type_count ||
            conversion_unit.expressions[child].type >= conversion_unit.layout.type_count) {
            continue;
        }
        if (conversion_unit.layout.types[expression->type].size == 2u &&
            conversion_unit.layout.types[conversion_unit.expressions[child].type].size == 8u) {
            narrowing_conversion = index;
        } else if (conversion_unit.layout.types[expression->type].size == 8u &&
                   conversion_unit.layout.types[expression->type].is_signed == CTOOL_TRUE &&
                   conversion_unit.layout.types[conversion_unit.expressions[child].type].size ==
                       8u &&
                   conversion_unit.layout.types[conversion_unit.expressions[child].type]
                           .is_signed == CTOOL_FALSE) {
            reverse_conversion = index;
        }
    }
    if (narrowing_conversion == CTOOL_C_AST_NONE || reverse_conversion == CTOOL_C_AST_NONE ||
        conversion_unit.expression_count == 0u ||
        sizeof(*invalid_conversion_expressions) >
            SIZE_MAX / (size_t)conversion_unit.expression_count) {
        (void)fprintf(stderr, "wide object conversion fixture metadata differs\n");
        goto cleanup;
    }
    invalid_conversion_expressions = (ctool_c_expression_t *)malloc(
        (size_t)conversion_unit.expression_count * sizeof(*invalid_conversion_expressions));
    invalid_reverse_conversion_expressions = (ctool_c_expression_t *)malloc(
        (size_t)conversion_unit.expression_count * sizeof(*invalid_reverse_conversion_expressions));
    if (invalid_conversion_expressions == NULL || invalid_reverse_conversion_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_conversion_expressions, conversion_unit.expressions,
                 (size_t)conversion_unit.expression_count *
                     sizeof(*invalid_conversion_expressions));
    invalid_conversion_expressions[narrowing_conversion].conversion =
        CTOOL_C_CONVERSION_INTEGER_PROMOTION;
    (void)memcpy(invalid_reverse_conversion_expressions, conversion_unit.expressions,
                 (size_t)conversion_unit.expression_count *
                     sizeof(*invalid_reverse_conversion_expressions));
    invalid_reverse_conversion_expressions[reverse_conversion].conversion =
        CTOOL_C_CONVERSION_USUAL_ARITHMETIC;
    invalid_conversion_unit = conversion_unit;
    invalid_conversion_unit.expressions = invalid_conversion_expressions;
    invalid_reverse_conversion_unit = conversion_unit;
    invalid_reverse_conversion_unit.expressions = invalid_reverse_conversion_expressions;
    for (index = 0u; index < operation_unit.expression_count; index++) {
        const ctool_c_expression_t *expression = &operation_unit.expressions[index];
        ctool_u32 child;
        if (expression->kind != CTOOL_C_EXPRESSION_IMPLICIT_CONVERSION ||
            expression->child_count != 1u ||
            expression->first_child >= operation_unit.expression_child_count ||
            expression->type >= operation_unit.layout.type_count) {
            continue;
        }
        child = operation_unit.expression_children[expression->first_child];
        if (child >= operation_unit.expression_count ||
            operation_unit.expressions[child].type >= operation_unit.layout.type_count ||
            operation_unit.expressions[child].type >= operation_unit.graph.type_count) {
            continue;
        }
        if (expression->conversion == CTOOL_C_CONVERSION_INTEGER_PROMOTION &&
            operation_unit.layout.types[expression->type].size == 8u &&
            operation_unit.layout.types[operation_unit.expressions[child].type].size == 8u &&
            operation_unit.graph.types[operation_unit.expressions[child].type].kind ==
                CTOOL_C_TYPE_ENUM) {
            wide_enum_promotion = index;
        } else if (expression->conversion == CTOOL_C_CONVERSION_USUAL_ARITHMETIC &&
                   operation_unit.layout.types[expression->type].size == 8u &&
                   operation_unit.layout.types[expression->type].is_signed == CTOOL_FALSE) {
            unsigned_wide_type = expression->type;
        }
    }
    if (wide_enum_promotion == CTOOL_C_AST_NONE || unsigned_wide_type == CTOOL_C_TYPE_NONE ||
        operation_unit.expression_count == 0u ||
        sizeof(*invalid_promotion_expressions) >
            SIZE_MAX / (size_t)operation_unit.expression_count) {
        (void)fprintf(stderr, "wide object promotion fixture metadata differs\n");
        goto cleanup;
    }
    invalid_promotion_expressions = (ctool_c_expression_t *)malloc(
        (size_t)operation_unit.expression_count * sizeof(*invalid_promotion_expressions));
    if (invalid_promotion_expressions == NULL) {
        goto cleanup;
    }
    (void)memcpy(invalid_promotion_expressions, operation_unit.expressions,
                 (size_t)operation_unit.expression_count * sizeof(*invalid_promotion_expressions));
    invalid_promotion_expressions[wide_enum_promotion].type = unsigned_wide_type;
    invalid_promotion_unit = operation_unit;
    invalid_promotion_unit.expressions = invalid_promotion_expressions;
    status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &first);
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &second);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &parameter_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &parameter_repeat);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &conversion_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &conversion_repeat);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &operation_output);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &operation_repeat);
    }
    if (status == CTOOL_OK) {
        status =
            ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &active_helper_output);
    }
    if (status == CTOOL_OK) {
        status =
            ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &active_helper_repeat);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 1024u, config.limits.output_bytes, &failure);
    }
    if (status == CTOOL_OK) {
        status = ctool_job_open_buffer(job, 16u, 64u, &limited);
    }
    if (!obj_test_check_status(status, CTOOL_OK, "wide return object buffers") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, first,
                                                       "first wide return object") ||
        !obj_test_expect_object_success_preserves_unit(job, &unit, second,
                                                       "repeat wide return object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    first_bytes = ctool_buffer_view(first);
    second_bytes = ctool_buffer_view(second);
    if (first_bytes.size != second_bytes.size ||
        memcmp(first_bytes.data, second_bytes.data, (size_t)first_bytes.size) != 0) {
        (void)fprintf(stderr, "wide return objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-return-object.o");
    object_source.contents = second_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide return object") ||
        !validate_wide_return_object(job, &object) ||
        !obj_test_expect_object_success_preserves_unit(job, &parameter_unit, parameter_output,
                                                       "wide parameter object ABI") ||
        !obj_test_expect_object_success_preserves_unit(job, &parameter_unit, parameter_repeat,
                                                       "repeat wide parameter object ABI")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    parameter_bytes = ctool_buffer_view(parameter_output);
    parameter_repeat_bytes = ctool_buffer_view(parameter_repeat);
    if (parameter_bytes.size != parameter_repeat_bytes.size ||
        memcmp(parameter_bytes.data, parameter_repeat_bytes.data, (size_t)parameter_bytes.size) !=
            0) {
        (void)fprintf(stderr, "wide parameter objects are not deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-parameter-object.o");
    object_source.contents = parameter_repeat_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide parameter object") ||
        !validate_wide_parameter_object(job, &object) ||
        !obj_test_expect_object_success_preserves_unit(job, &conversion_unit, conversion_output,
                                                       "wide conversion object") ||
        !obj_test_expect_object_success_preserves_unit(job, &conversion_unit, conversion_repeat,
                                                       "repeat wide conversion object") ||
        !obj_test_expect_object_success_preserves_unit(job, &operation_unit, operation_output,
                                                       "wide operation object") ||
        !obj_test_expect_object_success_preserves_unit(job, &operation_unit, operation_repeat,
                                                       "repeat wide operation object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &wide_count_operation_unit, failure, CTOOL_ERR_UNSUPPORTED,
            CTOOL_C_IR_DIAG_UNSUPPORTED_TYPE,
            "CupidC IR lowering does not yet support this value type", "wide shift count object") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_conversion_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide object narrowing mislabeled as integer promotion") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_reverse_conversion_unit, failure, CTOOL_ERR_INPUT,
            CTOOL_C_IR_DIAG_INVALID_UNIT, "CupidC IR lowering received an invalid translation unit",
            "unsigned wide object conversion mislabeled as usual "
            "arithmetic") ||
        !obj_test_expect_object_failure_preserves_unit(
            job, &invalid_promotion_unit, failure, CTOOL_ERR_INPUT, CTOOL_C_IR_DIAG_INVALID_UNIT,
            "CupidC IR lowering received an invalid translation unit",
            "wide enum object promotion to the wrong compatible type") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &active_helper_unit, active_helper_output, "active wide helper object") ||
        !obj_test_expect_object_success_preserves_unit(
            job, &active_helper_unit, active_helper_repeat, "repeat active wide helper object") ||
        !obj_test_expect_object_failure_preserves_unit(job, &operation_unit, limited,
                                                       CTOOL_ERR_LIMIT, CTOOL_C_EMIT_DIAG_LIMIT,
                                                       NULL, "limited wide operation object")) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    if (ctool_buffer_rewind(operation_output, 0u) != CTOOL_OK ||
        !obj_test_expect_object_success_preserves_unit(job, &operation_unit, operation_output,
                                                       "recovered wide operation object")) {
        goto cleanup;
    }
    conversion_bytes = ctool_buffer_view(conversion_output);
    conversion_repeat_bytes = ctool_buffer_view(conversion_repeat);
    operation_bytes = ctool_buffer_view(operation_output);
    operation_repeat_bytes = ctool_buffer_view(operation_repeat);
    active_helper_bytes = ctool_buffer_view(active_helper_output);
    active_helper_repeat_bytes = ctool_buffer_view(active_helper_repeat);
    if (conversion_bytes.size != conversion_repeat_bytes.size ||
        memcmp(conversion_bytes.data, conversion_repeat_bytes.data,
               (size_t)conversion_bytes.size) != 0 ||
        operation_bytes.size != operation_repeat_bytes.size ||
        memcmp(operation_bytes.data, operation_repeat_bytes.data, (size_t)operation_bytes.size) !=
            0 ||
        active_helper_bytes.size != active_helper_repeat_bytes.size ||
        memcmp(active_helper_bytes.data, active_helper_repeat_bytes.data,
               (size_t)active_helper_bytes.size) != 0) {
        (void)fprintf(stderr, "wide conversion or operation objects are not "
                              "deterministic\n");
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-conversion-object.o");
    object_source.contents = conversion_repeat_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide conversion object") ||
        !validate_wide_conversion_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/wide-operation-object.o");
    object_source.contents = operation_repeat_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read wide operation object") ||
        !validate_wide_operation_object(job, &object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    object_source.path.text = ctool_string("/active-wide-helper-object.o");
    object_source.contents = active_helper_repeat_bytes;
    (void)memset(&object, 0xa5, sizeof(object));
    status = ctool_elf32_read(job, &object_source, &object);
    if (!obj_test_check_status(status, CTOOL_OK, "read active wide helper object") ||
        !validate_active_wide_helper_object(&object)) {
        (void)ctool_job_render_diagnostics(job);
        goto cleanup;
    }
    passed = 1;

cleanup:
    free(invalid_conversion_expressions);
    free(invalid_reverse_conversion_expressions);
    free(invalid_promotion_expressions);
    if (limited != (ctool_buffer_t *)0) {
        ctool_buffer_close(limited);
    }
    if (failure != (ctool_buffer_t *)0) {
        ctool_buffer_close(failure);
    }
    if (active_helper_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(active_helper_output);
    }
    if (active_helper_repeat != (ctool_buffer_t *)0) {
        ctool_buffer_close(active_helper_repeat);
    }
    if (operation_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(operation_output);
    }
    if (operation_repeat != (ctool_buffer_t *)0) {
        ctool_buffer_close(operation_repeat);
    }
    if (conversion_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(conversion_output);
    }
    if (conversion_repeat != (ctool_buffer_t *)0) {
        ctool_buffer_close(conversion_repeat);
    }
    if (parameter_repeat != (ctool_buffer_t *)0) {
        ctool_buffer_close(parameter_repeat);
    }
    if (parameter_output != (ctool_buffer_t *)0) {
        ctool_buffer_close(parameter_output);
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
        (void)puts("wide-returns: ok");
        return 0;
    }
    return 1;
}
