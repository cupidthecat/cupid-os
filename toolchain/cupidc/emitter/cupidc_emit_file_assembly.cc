/**
 * @file cupidc_emit_file_assembly.cc
 * @brief Emit supported file-scope assembly definitions.
 *
 * Identifies supported x87, cdecl bridge, and nonlocal-jump routines and
 * defines their symbols, code, and constants.
 */

#include "cupidc_emit_internal.h"

static ctool_bool cemit_dglibc_legacy_template_equal(ctool_string_t text) {
    static const char legacy_template[] = ".global dg_setjmp\n"
                                          "dg_setjmp:\n"
                                          "    movl  4(%esp), %eax\n"
                                          "    movl  %ebx,  0(%eax)\n"
                                          "    movl  %esi,  4(%eax)\n"
                                          "    movl  %edi,  8(%eax)\n"
                                          "    movl  %ebp, 12(%eax)\n"
                                          "    movl  %esp, 16(%eax)\n"
                                          "    movl  (%esp), %ecx\n"
                                          "    movl  %ecx, 20(%eax)\n"
                                          "    xorl  %eax, %eax\n"
                                          "    ret\n"
                                          ".global dg_longjmp\n"
                                          "dg_longjmp:\n"
                                          "    movl  4(%esp), %eax\n"
                                          "    movl  8(%esp), %ecx\n"
                                          "    testl %ecx, %ecx\n"
                                          "    jnz   1f\n"
                                          "    movl  $1, %ecx\n"
                                          "1:\n"
                                          "    movl  0(%eax), %ebx\n"
                                          "    movl  4(%eax), %esi\n"
                                          "    movl  8(%eax), %edi\n"
                                          "    movl 12(%eax), %ebp\n"
                                          "    movl 16(%eax), %esp\n"
                                          "    movl 20(%eax), %edx\n"
                                          "    movl  %ecx,  %eax\n"
                                          "    jmp  *%edx\n";
    return cemit_strings_equal(text, ctool_string(legacy_template));
}

cemit_file_assembly_kind_t cemit_file_assembly_template_kind(ctool_string_t text) {
    static const char *const templates[] = {
        "",
        ".text\n\t.globl sqrt\n\t.type  sqrt, @function\n"
        "sqrt:\n\tmovsd  4(%esp), %xmm0\n\t"
        "sqrtsd %xmm0, %xmm0\n\tret\n\t.size  sqrt, .-sqrt\n",
        ".text\n\t.globl sqrtf\n\t.type  sqrtf, @function\n"
        "sqrtf:\n\tmovss  4(%esp), %xmm0\n\t"
        "sqrtss %xmm0, %xmm0\n\tret\n\t.size  sqrtf, .-sqrtf\n",
        ".text\n\t.globl sin\n\t.type  sin, @function\n"
        "sin:\n\tfldl   4(%esp)\n\tfsin\n\tsub    $8, %esp\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  sin, .-sin\n",
        ".text\n\t.globl sinf\n\t.type  sinf, @function\n"
        "sinf:\n\tflds   4(%esp)\n\tfsin\n\tsub    $4, %esp\n\t"
        "fstps  (%esp)\n\tmovss  (%esp), %xmm0\n\t"
        "add    $4, %esp\n\tret\n\t.size  sinf, .-sinf\n",
        ".text\n\t.globl cos\n\t.type  cos, @function\n"
        "cos:\n\tfldl   4(%esp)\n\tfcos\n\tsub    $8, %esp\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  cos, .-cos\n",
        ".text\n\t.globl cosf\n\t.type  cosf, @function\n"
        "cosf:\n\tflds   4(%esp)\n\tfcos\n\tsub    $4, %esp\n\t"
        "fstps  (%esp)\n\tmovss  (%esp), %xmm0\n\t"
        "add    $4, %esp\n\tret\n\t.size  cosf, .-cosf\n",
        ".text\n\t.globl tan\n\t.type  tan, @function\n"
        "tan:\n\tfldl   4(%esp)\n\tfptan\n\tfstp   %st(0)\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  tan, .-tan\n",
        ".text\n\t.globl tanf\n\t.type  tanf, @function\n"
        "tanf:\n\tflds   4(%esp)\n\tfptan\n\tfstp   %st(0)\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  tanf, .-tanf\n",
        ".text\n\t.globl atan\n\t.type  atan, @function\n"
        "atan:\n\tfldl   4(%esp)\n\tfld1\n\tfpatan\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  atan, .-atan\n",
        ".text\n\t.globl atanf\n\t.type  atanf, @function\n"
        "atanf:\n\tflds   4(%esp)\n\tfld1\n\tfpatan\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  atanf, .-atanf\n",
        ".text\n\t.globl atan2\n\t.type  atan2, @function\n"
        "atan2:\n\tfldl    4(%esp)\n\tfldl   12(%esp)\n\t"
        "fpatan\n\tsub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  atan2, .-atan2\n",
        ".text\n\t.globl atan2f\n\t.type  atan2f, @function\n"
        "atan2f:\n\tflds    4(%esp)\n\tflds    8(%esp)\n\t"
        "fpatan\n\tsub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  atan2f, .-atan2f\n",
        ".text\n\t.globl fabs\n\t.type  fabs, @function\n"
        "fabs:\n\tmovsd  4(%esp), %xmm0\n\t"
        "andpd  fabs_mask_d, %xmm0\n\tret\n\t"
        ".size  fabs, .-fabs\n",
        ".text\n\t.globl fabsf\n\t.type  fabsf, @function\n"
        "fabsf:\n\tmovss  4(%esp), %xmm0\n\t"
        "andps  fabs_mask_s, %xmm0\n\tret\n\t"
        ".size  fabsf, .-fabsf\n",
        ".text\n\t.globl floor\n\t.type  floor, @function\n"
        "floor:\n\tfldl   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0400, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  floor, .-floor\n",
        ".text\n\t.globl floorf\n\t.type  floorf, @function\n"
        "floorf:\n\tflds   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0400, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstps  4(%esp)\n\t"
        "movss  4(%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  floorf, .-floorf\n",
        ".text\n\t.globl ceil\n\t.type  ceil, @function\n"
        "ceil:\n\tfldl   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0800, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  ceil, .-ceil\n",
        ".text\n\t.globl ceilf\n\t.type  ceilf, @function\n"
        "ceilf:\n\tflds   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0800, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstps  4(%esp)\n\t"
        "movss  4(%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  ceilf, .-ceilf\n",
        ".text\n\t.globl round\n\t.type  round, @function\n"
        "round:\n\tfldl   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\tmovw   %ax, 2(%esp)\n\t"
        "fldcw  2(%esp)\n\tfrndint\n\tfldcw  (%esp)\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  round, .-round\n",
        ".text\n\t.globl roundf\n\t.type  roundf, @function\n"
        "roundf:\n\tflds   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\tmovw   %ax, 2(%esp)\n\t"
        "fldcw  2(%esp)\n\tfrndint\n\tfldcw  (%esp)\n\t"
        "fstps  4(%esp)\n\tmovss  4(%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  roundf, .-roundf\n",
        ".text\n\t.globl trunc\n\t.type  trunc, @function\n"
        "trunc:\n\tfldl   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0C00, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  trunc, .-trunc\n",
        ".text\n\t.globl truncf\n\t.type  truncf, @function\n"
        "truncf:\n\tflds   4(%esp)\n\tsub    $8, %esp\n\t"
        "fnstcw (%esp)\n\tmovw   (%esp), %ax\n\t"
        "andw   $0xF3FF, %ax\n\torw    $0x0C00, %ax\n\t"
        "movw   %ax, 2(%esp)\n\tfldcw  2(%esp)\n\t"
        "frndint\n\tfldcw  (%esp)\n\tfstps  4(%esp)\n\t"
        "movss  4(%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  truncf, .-truncf\n",
        ".text\n\t.globl fmod\n\t.type  fmod, @function\n"
        "fmod:\n\tfldl   12(%esp)\n\tfldl    4(%esp)\n\t"
        "1:\n\tfprem\n\tfnstsw %ax\n\t"
        "testw  $0x0400, %ax\n\tjnz    1b\n\t"
        "fstp   %st(1)\n\tsub    $8, %esp\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  fmod, .-fmod\n",
        ".text\n\t.globl fmodf\n\t.type  fmodf, @function\n"
        "fmodf:\n\tflds   8(%esp)\n\tflds   4(%esp)\n\t"
        "1:\n\tfprem\n\tfnstsw %ax\n\t"
        "testw  $0x0400, %ax\n\tjnz    1b\n\t"
        "fstp   %st(1)\n\tsub    $4, %esp\n\t"
        "fstps  (%esp)\n\tmovss  (%esp), %xmm0\n\t"
        "add    $4, %esp\n\tret\n\t.size  fmodf, .-fmodf\n",
        ".text\n\t.globl exp2\n\t.type  exp2, @function\n"
        "exp2:\n\tfldl   4(%esp)\n\tfld    %st(0)\n\t"
        "frndint\n\tfsubr  %st, %st(1)\n\tfxch\n\t"
        "f2xm1\n\tfld1\n\tfaddp\n\tfscale\n\t"
        "fstp   %st(1)\n\tsub    $8, %esp\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  exp2, .-exp2\n",
        ".text\n\t.globl exp2f\n\t.type  exp2f, @function\n"
        "exp2f:\n\tflds   4(%esp)\n\tfld    %st(0)\n\t"
        "frndint\n\tfsubr  %st, %st(1)\n\tfxch\n\t"
        "f2xm1\n\tfld1\n\tfaddp\n\tfscale\n\t"
        "fstp   %st(1)\n\tsub    $4, %esp\n\t"
        "fstps  (%esp)\n\tmovss  (%esp), %xmm0\n\t"
        "add    $4, %esp\n\tret\n\t.size  exp2f, .-exp2f\n",
        ".text\n\t.globl exp\n\t.type  exp, @function\n"
        "exp:\n\tfldl   4(%esp)\n\t"
        "fldl   libm_log2e_const\n\tfmulp\n\t"
        "fld    %st(0)\n\tfrndint\n\t"
        "fsubr  %st, %st(1)\n\tfxch\n\tf2xm1\n\t"
        "fld1\n\tfaddp\n\tfscale\n\tfstp   %st(1)\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  exp, .-exp\n",
        ".text\n\t.globl expf\n\t.type  expf, @function\n"
        "expf:\n\tflds   4(%esp)\n\t"
        "fldl   libm_log2e_const\n\tfmulp\n\t"
        "fld    %st(0)\n\tfrndint\n\t"
        "fsubr  %st, %st(1)\n\tfxch\n\tf2xm1\n\t"
        "fld1\n\tfaddp\n\tfscale\n\tfstp   %st(1)\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  expf, .-expf\n",
        ".text\n\t.globl log2\n\t.type  log2, @function\n"
        "log2:\n\tfld1\n\tfldl   4(%esp)\n\tfyl2x\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  log2, .-log2\n",
        ".text\n\t.globl log2f\n\t.type  log2f, @function\n"
        "log2f:\n\tfld1\n\tflds   4(%esp)\n\tfyl2x\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  log2f, .-log2f\n",
        ".text\n\t.globl log\n\t.type  log, @function\n"
        "log:\n\tfldl   libm_ln2_const\n\t"
        "fldl   4(%esp)\n\tfyl2x\n\tsub    $8, %esp\n\t"
        "fstpl  (%esp)\n\tmovsd  (%esp), %xmm0\n\t"
        "add    $8, %esp\n\tret\n\t.size  log, .-log\n",
        ".text\n\t.globl logf\n\t.type  logf, @function\n"
        "logf:\n\tfldl   libm_ln2_const\n\t"
        "flds   4(%esp)\n\tfyl2x\n\tsub    $4, %esp\n\t"
        "fstps  (%esp)\n\tmovss  (%esp), %xmm0\n\t"
        "add    $4, %esp\n\tret\n\t.size  logf, .-logf\n",
        ".text\n\t.globl pow\n\t.type  pow, @function\n"
        "pow:\n\tpushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "pushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "call   libm_pow_impl\n\tadd    $16, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  pow, .-pow\n",
        ".text\n\t.globl powf\n\t.type  powf, @function\n"
        "powf:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_powf_impl\n\tadd    $8, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  powf, .-powf\n",
        ".text\n\t.globl asin\n\t.type  asin, @function\n"
        "asin:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_asin_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  asin, .-asin\n",
        ".text\n\t.globl asinf\n\t.type  asinf, @function\n"
        "asinf:\n\tpushl  4(%esp)\n\t"
        "call   libm_asinf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  asinf, .-asinf\n",
        ".text\n\t.globl acos\n\t.type  acos, @function\n"
        "acos:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_acos_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  acos, .-acos\n",
        ".text\n\t.globl acosf\n\t.type  acosf, @function\n"
        "acosf:\n\tpushl  4(%esp)\n\t"
        "call   libm_acosf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  acosf, .-acosf\n",
        ".text\n\t.globl sinh\n\t.type  sinh, @function\n"
        "sinh:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_sinh_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  sinh, .-sinh\n",
        ".text\n\t.globl sinhf\n\t.type  sinhf, @function\n"
        "sinhf:\n\tpushl  4(%esp)\n\t"
        "call   libm_sinhf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  sinhf, .-sinhf\n",
        ".text\n\t.globl cosh\n\t.type  cosh, @function\n"
        "cosh:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_cosh_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  cosh, .-cosh\n",
        ".text\n\t.globl coshf\n\t.type  coshf, @function\n"
        "coshf:\n\tpushl  4(%esp)\n\t"
        "call   libm_coshf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  coshf, .-coshf\n",
        ".text\n\t.globl tanh\n\t.type  tanh, @function\n"
        "tanh:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_tanh_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  tanh, .-tanh\n",
        ".text\n\t.globl tanhf\n\t.type  tanhf, @function\n"
        "tanhf:\n\tpushl  4(%esp)\n\t"
        "call   libm_tanhf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  tanhf, .-tanhf\n",
        ".text\n\t.globl cbrt\n\t.type  cbrt, @function\n"
        "cbrt:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_cbrt_impl\n\tadd    $8, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  cbrt, .-cbrt\n",
        ".text\n\t.globl cbrtf\n\t.type  cbrtf, @function\n"
        "cbrtf:\n\tpushl  4(%esp)\n\t"
        "call   libm_cbrtf_impl\n\tadd    $4, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  cbrtf, .-cbrtf\n",
        ".text\n\t.globl hypot\n\t.type  hypot, @function\n"
        "hypot:\n\tpushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "pushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "call   libm_hypot_impl\n\tadd    $16, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  hypot, .-hypot\n",
        ".text\n\t.globl hypotf\n\t.type  hypotf, @function\n"
        "hypotf:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_hypotf_impl\n\tadd    $8, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  hypotf, .-hypotf\n",
        ".text\n\t.globl nextafter\n\t.type  nextafter, @function\n"
        "nextafter:\n\tpushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "pushl  16(%esp)\n\tpushl  16(%esp)\n\t"
        "call   libm_nextafter_impl\n\tadd    $16, %esp\n\t"
        "sub    $8, %esp\n\tfstpl  (%esp)\n\t"
        "movsd  (%esp), %xmm0\n\tadd    $8, %esp\n\t"
        "ret\n\t.size  nextafter, .-nextafter\n",
        ".text\n\t.globl nextafterf\n\t.type  nextafterf, @function\n"
        "nextafterf:\n\tpushl  8(%esp)\n\tpushl  8(%esp)\n\t"
        "call   libm_nextafterf_impl\n\tadd    $8, %esp\n\t"
        "sub    $4, %esp\n\tfstps  (%esp)\n\t"
        "movss  (%esp), %xmm0\n\tadd    $4, %esp\n\t"
        "ret\n\t.size  nextafterf, .-nextafterf\n",
        ".section .rodata\n\t.align 16\n"
        "fabs_mask_d:\n\t.quad 0x7FFFFFFFFFFFFFFF\n\t"
        ".quad 0x7FFFFFFFFFFFFFFF\n"
        "fabs_mask_s:\n\t.long 0x7FFFFFFF\n\t"
        ".long 0x7FFFFFFF\n\t.long 0x7FFFFFFF\n\t"
        ".long 0x7FFFFFFF\n\t.text\n",
        ".section .rodata\n\t.align 8\n"
        "libm_log2e_const:\n\t.quad 0x3FF71547652B82FE\n"
        "libm_ln2_const:\n\t.quad 0x3FE62E42FEFA39EF\n"
        ".text\n",
        ".global dg_setjmp\n"
        "dg_setjmp:\n"
        "    movl  4(%esp), %eax\n"
        "    movl  %ebx,  0(%eax)\n"
        "    movl  %esi,  4(%eax)\n"
        "    movl  %edi,  8(%eax)\n"
        "    movl  %ebp, 12(%eax)\n"
        "    leal  4(%esp), %ecx\n"
        "    movl  %ecx, 16(%eax)\n"
        "    movl  (%esp), %ecx\n"
        "    movl  %ecx, 20(%eax)\n"
        "    xorl  %eax, %eax\n"
        "    ret\n"
        ".global dg_longjmp\n"
        "dg_longjmp:\n"
        "    movl  4(%esp), %eax\n"
        "    movl  8(%esp), %ecx\n"
        "    testl %ecx, %ecx\n"
        "    jnz   1f\n"
        "    movl  $1, %ecx\n"
        "1:\n"
        "    movl  0(%eax), %ebx\n"
        "    movl  4(%eax), %esi\n"
        "    movl  8(%eax), %edi\n"
        "    movl 12(%eax), %ebp\n"
        "    movl 16(%eax), %esp\n"
        "    movl 20(%eax), %edx\n"
        "    movl  %ecx,  %eax\n"
        "    jmp  *%edx\n"};
    ctool_u32 kind;
    if (cemit_dglibc_legacy_template_equal(text) == CTOOL_TRUE) {
        return CEMIT_FILE_ASSEMBLY_DGLIBC_JUMPS;
    }
    for (kind = 1u; kind < CEMIT_FILE_ASSEMBLY_COUNT; kind++) {
        if (cemit_strings_equal(text, ctool_string(templates[kind])) == CTOOL_TRUE ||
            (kind >= (ctool_u32)CEMIT_FILE_ASSEMBLY_EXP2 &&
             kind <= (ctool_u32)CEMIT_FILE_ASSEMBLY_EXPF &&
             cemit_x87_fraction_template_equal(text, templates[kind]) == CTOOL_TRUE)) {
            return (cemit_file_assembly_kind_t)kind;
        }
    }
    return CEMIT_FILE_ASSEMBLY_NONE;
}

static const char *cemit_file_assembly_function_name(cemit_file_assembly_kind_t kind) {
    static const char *const names[] = {
        "",      "sqrt",  "sqrtf",  "sin",    "sinf",      "cos",        "cosf",  "tan",    "tanf",
        "atan",  "atanf", "atan2",  "atan2f", "fabs",      "fabsf",      "floor", "floorf", "ceil",
        "ceilf", "round", "roundf", "trunc",  "truncf",    "fmod",       "fmodf", "exp2",   "exp2f",
        "exp",   "expf",  "log2",   "log2f",  "log",       "logf",       "pow",   "powf",   "asin",
        "asinf", "acos",  "acosf",  "sinh",   "sinhf",     "cosh",       "coshf", "tanh",   "tanhf",
        "cbrt",  "cbrtf", "hypot",  "hypotf", "nextafter", "nextafterf", "",      "",       ""};
    return kind > CEMIT_FILE_ASSEMBLY_NONE && kind < CEMIT_FILE_ASSEMBLY_COUNT
               ? names[(ctool_u32)kind]
               : "";
}

static ctool_bool cemit_file_assembly_is_cdecl_bridge(cemit_file_assembly_kind_t kind) {
    return kind >= CEMIT_FILE_ASSEMBLY_POW && kind <= CEMIT_FILE_ASSEMBLY_NEXTAFTERF ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
}

static const char *cemit_file_assembly_cdecl_callee_name(cemit_file_assembly_kind_t kind) {
    static const char *const names[] = {
        "libm_pow_impl",       "libm_powf_impl",      "libm_asin_impl",  "libm_asinf_impl",
        "libm_acos_impl",      "libm_acosf_impl",     "libm_sinh_impl",  "libm_sinhf_impl",
        "libm_cosh_impl",      "libm_coshf_impl",     "libm_tanh_impl",  "libm_tanhf_impl",
        "libm_cbrt_impl",      "libm_cbrtf_impl",     "libm_hypot_impl", "libm_hypotf_impl",
        "libm_nextafter_impl", "libm_nextafterf_impl"};
    ctool_u32 index;
    if (cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_FALSE) {
        return "";
    }
    index = (ctool_u32)kind - (ctool_u32)CEMIT_FILE_ASSEMBLY_POW;
    return index < (ctool_u32)(sizeof(names) / sizeof(names[0])) ? names[index] : "";
}

static ctool_u32 cemit_file_assembly_parameter_count(cemit_file_assembly_kind_t kind) {
    if (kind == CEMIT_FILE_ASSEMBLY_ATAN2 || kind == CEMIT_FILE_ASSEMBLY_ATAN2F ||
        kind == CEMIT_FILE_ASSEMBLY_FMOD || kind == CEMIT_FILE_ASSEMBLY_FMODF ||
        kind == CEMIT_FILE_ASSEMBLY_POW || kind == CEMIT_FILE_ASSEMBLY_POWF ||
        kind == CEMIT_FILE_ASSEMBLY_HYPOT || kind == CEMIT_FILE_ASSEMBLY_HYPOTF ||
        kind == CEMIT_FILE_ASSEMBLY_NEXTAFTER || kind == CEMIT_FILE_ASSEMBLY_NEXTAFTERF) {
        return 2u;
    }
    if (kind > CEMIT_FILE_ASSEMBLY_NONE && kind < CEMIT_FILE_ASSEMBLY_FABS_MASKS) {
        return 1u;
    }
    return 0u;
}

ctool_bool cemit_file_assembly_has_text_relocation(cemit_file_assembly_kind_t kind) {
    return kind == CEMIT_FILE_ASSEMBLY_FABS || kind == CEMIT_FILE_ASSEMBLY_FABSF ||
                   kind == CEMIT_FILE_ASSEMBLY_EXP || kind == CEMIT_FILE_ASSEMBLY_EXPF ||
                   kind == CEMIT_FILE_ASSEMBLY_LOG || kind == CEMIT_FILE_ASSEMBLY_LOGF ||
                   cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_file_assembly_scalar_type_matches(const cemit_context_t *context,
                                                          ctool_u32 type,
                                                          ctool_bool single_precision) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout = type < context->unit->layout.type_count
                                              ? &context->unit->layout.types[type]
                                              : (const ctool_c_type_layout_t *)0;
    return node != (const ctool_c_type_node_t *)0 && layout != (const ctool_c_type_layout_t *)0 &&
                   node->qualifiers == 0u &&
                   node->kind == (single_precision == CTOOL_TRUE ? CTOOL_C_TYPE_FLOAT
                                                                 : CTOOL_C_TYPE_DOUBLE) &&
                   layout->is_object == CTOOL_TRUE && layout->is_complete_object == CTOOL_TRUE &&
                   layout->size == (single_precision == CTOOL_TRUE ? 4u : 8u)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_dglibc_integer_type_matches(const cemit_context_t *context, ctool_u32 type,
                                                    ctool_bool is_unsigned) {
    const ctool_c_type_node_t *node = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout = type < context->unit->layout.type_count
                                              ? &context->unit->layout.types[type]
                                              : (const ctool_c_type_layout_t *)0;
    return node != (const ctool_c_type_node_t *)0 && layout != (const ctool_c_type_layout_t *)0 &&
                   node->qualifiers == 0u &&
                   node->kind == (is_unsigned == CTOOL_TRUE ? CTOOL_C_TYPE_UNSIGNED_INT
                                                            : CTOOL_C_TYPE_SIGNED_INT) &&
                   layout->is_integer == CTOOL_TRUE && layout->size == 4u &&
                   layout->is_signed == (is_unsigned == CTOOL_TRUE ? CTOOL_FALSE : CTOOL_TRUE)
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_dglibc_environment_pointer_type_matches(const cemit_context_t *context,
                                                                ctool_u32 type) {
    const ctool_c_type_node_t *pointer = cemit_unwrapped_type(context, type);
    const ctool_c_type_layout_t *layout = type < context->unit->layout.type_count
                                              ? &context->unit->layout.types[type]
                                              : (const ctool_c_type_layout_t *)0;
    return pointer != (const ctool_c_type_node_t *)0 &&
                   layout != (const ctool_c_type_layout_t *)0 &&
                   pointer->kind == CTOOL_C_TYPE_POINTER && pointer->qualifiers == 0u &&
                   layout->is_complete_object == CTOOL_TRUE && layout->size == 4u &&
                   cemit_dglibc_integer_type_matches(context, pointer->referenced_type,
                                                     CTOOL_TRUE) == CTOOL_TRUE
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

static ctool_bool cemit_dglibc_jump_function_type_matches(const cemit_context_t *context,
                                                          ctool_u32 type, ctool_bool is_longjmp) {
    const ctool_c_type_node_t *function = cemit_unwrapped_type(context, type);
    ctool_u32 expected_parameters = is_longjmp == CTOOL_TRUE ? 2u : 1u;
    if (function == (const ctool_c_type_node_t *)0 || function->kind != CTOOL_C_TYPE_FUNCTION ||
        function->qualifiers != 0u || function->has_prototype != CTOOL_TRUE ||
        function->variadic != CTOOL_FALSE || function->parameter_count != expected_parameters ||
        function->first_parameter > context->unit->graph.parameter_type_count ||
        function->parameter_count >
            context->unit->graph.parameter_type_count - function->first_parameter ||
        cemit_dglibc_environment_pointer_type_matches(
            context, context->unit->graph.parameter_types[function->first_parameter]) ==
            CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    if (is_longjmp == CTOOL_TRUE) {
        const ctool_c_type_node_t *result =
            cemit_unwrapped_type(context, function->referenced_type);
        return result != (const ctool_c_type_node_t *)0 && result->kind == CTOOL_C_TYPE_VOID &&
                       result->qualifiers == 0u &&
                       cemit_dglibc_integer_type_matches(
                           context,
                           context->unit->graph.parameter_types[function->first_parameter + 1u],
                           CTOOL_FALSE) == CTOOL_TRUE
                   ? CTOOL_TRUE
                   : CTOOL_FALSE;
    }
    return cemit_dglibc_integer_type_matches(context, function->referenced_type, CTOOL_FALSE);
}

static ctool_bool cemit_file_assembly_function_type_matches(const cemit_context_t *context,
                                                            ctool_u32 type,
                                                            cemit_file_assembly_kind_t kind) {
    const ctool_c_type_node_t *function = cemit_unwrapped_type(context, type);
    ctool_bool single_precision = (((ctool_u32)kind - 1u) & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_u32 expected_parameters = cemit_file_assembly_parameter_count(kind);
    ctool_u32 parameter;
    if (function == (const ctool_c_type_node_t *)0 || expected_parameters == 0u ||
        function->kind != CTOOL_C_TYPE_FUNCTION || function->has_prototype != CTOOL_TRUE ||
        function->variadic != CTOOL_FALSE || function->parameter_count != expected_parameters ||
        function->first_parameter > context->unit->graph.parameter_type_count ||
        function->parameter_count >
            context->unit->graph.parameter_type_count - function->first_parameter ||
        cemit_file_assembly_scalar_type_matches(context, function->referenced_type,
                                                single_precision) == CTOOL_FALSE) {
        return CTOOL_FALSE;
    }
    for (parameter = 0u; parameter < expected_parameters; parameter++) {
        if (cemit_file_assembly_scalar_type_matches(
                context,
                context->unit->graph.parameter_types[function->first_parameter + parameter],
                single_precision) == CTOOL_FALSE) {
            return CTOOL_FALSE;
        }
    }
    return CTOOL_TRUE;
}

ctool_status_t cemit_index_file_assemblies(cemit_context_t *context) {
    ctool_u32 index;
    if (context->ir.file_assembly_count != context->unit->file_assembly_count ||
        (context->ir.file_assembly_count != 0u &&
         (context->ir.file_assemblies == (const ctool_u32 *)0 ||
          context->file_assembly_bindings == (ctool_u32 *)0 ||
          context->file_assembly_callee_bindings == (ctool_u32 *)0 ||
          context->file_assembly_kinds == (ctool_u32 *)0))) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    context->fabs_mask_assembly = CTOOL_C_AST_NONE;
    context->fabs_mask_d_symbol = CTOOL_C_AST_NONE;
    context->fabs_mask_s_symbol = CTOOL_C_AST_NONE;
    context->exp_log_constant_assembly = CTOOL_C_AST_NONE;
    context->log2e_constant_symbol = CTOOL_C_AST_NONE;
    context->ln2_constant_symbol = CTOOL_C_AST_NONE;
    for (index = 0u; index < context->ir.file_assembly_count; index++) {
        ctool_u32 assembly_index = context->ir.file_assemblies[index];
        const ctool_c_assembly_t *assembly;
        cemit_file_assembly_kind_t kind;
        if (assembly_index != index || assembly_index >= context->unit->file_assembly_count) {
            return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
        }
        assembly = &context->unit->file_assemblies[assembly_index];
        kind = cemit_file_assembly_template_kind(assembly->template_text);
        if (kind == CEMIT_FILE_ASSEMBLY_NONE) {
            return cemit_emit_failure(context, CTOOL_ERR_UNSUPPORTED, CTOOL_C_EMIT_DIAG_UNSUPPORTED,
                                      &assembly->location,
                                      "GNU file-scope assembly template is outside this i386 "
                                      "emission slice");
        }
        context->file_assembly_bindings[index] = CTOOL_C_AST_NONE;
        context->file_assembly_callee_bindings[index] = CTOOL_C_AST_NONE;
        context->file_assembly_kinds[index] = (ctool_u32)kind;
        if (kind == CEMIT_FILE_ASSEMBLY_FABS_MASKS) {
            ctool_u32 binding;
            if (context->fabs_mask_assembly != CTOOL_C_AST_NONE) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU fabs mask block is defined twice");
            }
            for (binding = 0u; binding < context->unit->binding_count; binding++) {
                ctool_string_t name = context->unit->bindings[binding].name;
                if (cemit_strings_equal(name, ctool_string("fabs_mask_d")) == CTOOL_TRUE ||
                    cemit_strings_equal(name, ctool_string("fabs_mask_s")) == CTOOL_TRUE) {
                    return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                              &assembly->location,
                                              "GNU fabs mask label conflicts with a C declaration");
                }
            }
            context->fabs_mask_assembly = index;
        } else if (kind == CEMIT_FILE_ASSEMBLY_EXP_LOG_CONSTANTS) {
            ctool_u32 binding;
            if (context->exp_log_constant_assembly != CTOOL_C_AST_NONE) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU exp/log constant block is defined twice");
            }
            for (binding = 0u; binding < context->unit->binding_count; binding++) {
                ctool_string_t name = context->unit->bindings[binding].name;
                if (cemit_strings_equal(name, ctool_string("libm_log2e_const")) == CTOOL_TRUE ||
                    cemit_strings_equal(name, ctool_string("libm_ln2_const")) == CTOOL_TRUE) {
                    return cemit_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL, &assembly->location,
                        "GNU exp/log constant label conflicts with a C declaration");
                }
            }
            context->exp_log_constant_assembly = index;
        }
    }
    for (index = 0u; index < context->ir.file_assembly_count; index++) {
        const ctool_c_assembly_t *assembly =
            &context->unit->file_assemblies[context->ir.file_assemblies[index]];
        cemit_file_assembly_kind_t kind =
            (cemit_file_assembly_kind_t)context->file_assembly_kinds[index];
        const char *name;
        ctool_u32 binding;
        ctool_bool found = CTOOL_FALSE;
        ctool_u32 prior;
        if (kind == CEMIT_FILE_ASSEMBLY_DGLIBC_JUMPS) {
            ctool_u32 setjmp_binding = CTOOL_C_AST_NONE;
            ctool_u32 longjmp_binding = CTOOL_C_AST_NONE;
            ctool_bool legacy = cemit_dglibc_legacy_template_equal(assembly->template_text);
            for (binding = 0u; binding < context->unit->binding_count; binding++) {
                const ctool_c_binding_t *candidate = &context->unit->bindings[binding];
                if (cemit_strings_equal(candidate->name, ctool_string("dg_setjmp")) == CTOOL_TRUE) {
                    setjmp_binding = binding;
                } else if (cemit_strings_equal(candidate->name, ctool_string("dg_longjmp")) ==
                           CTOOL_TRUE) {
                    longjmp_binding = binding;
                }
            }
            if (setjmp_binding == CTOOL_C_AST_NONE || longjmp_binding == CTOOL_C_AST_NONE) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU dglibc jump assembly requires matching external "
                                          "declarations");
            }
            {
                const ctool_c_binding_t *setjmp_candidate =
                    &context->unit->bindings[setjmp_binding];
                const ctool_c_binding_t *longjmp_candidate =
                    &context->unit->bindings[longjmp_binding];
                if (setjmp_candidate->kind != CTOOL_C_BINDING_FUNCTION ||
                    longjmp_candidate->kind != CTOOL_C_BINDING_FUNCTION ||
                    setjmp_candidate->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
                    longjmp_candidate->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
                    setjmp_candidate->file_scope_visible != CTOOL_TRUE ||
                    longjmp_candidate->file_scope_visible != CTOOL_TRUE ||
                    setjmp_candidate->attributes !=
                        (legacy == CTOOL_TRUE ? 0u : CTOOL_C_DECL_ATTR_RETURNS_TWICE) ||
                    longjmp_candidate->attributes !=
                        (legacy == CTOOL_TRUE ? 0u : CTOOL_C_DECL_ATTR_NORETURN) ||
                    context->binding_function_definitions[setjmp_binding] != CTOOL_C_AST_NONE ||
                    context->binding_function_definitions[longjmp_binding] != CTOOL_C_AST_NONE ||
                    cemit_dglibc_jump_function_type_matches(context, setjmp_candidate->type,
                                                            CTOOL_FALSE) == CTOOL_FALSE ||
                    cemit_dglibc_jump_function_type_matches(context, longjmp_candidate->type,
                                                            CTOOL_TRUE) == CTOOL_FALSE) {
                    return cemit_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL, &assembly->location,
                        "GNU dglibc jump assembly does not match its external "
                        "function declarations");
                }
            }
            for (prior = 0u; prior < index; prior++) {
                if (context->file_assembly_bindings[prior] == setjmp_binding ||
                    context->file_assembly_callee_bindings[prior] == longjmp_binding) {
                    return cemit_emit_failure(
                        context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL, &assembly->location,
                        "GNU dglibc jump assembly defines its functions twice");
                }
            }
            context->file_assembly_bindings[index] = setjmp_binding;
            context->file_assembly_callee_bindings[index] = longjmp_binding;
            context->binding_needed[setjmp_binding] = CTOOL_TRUE;
            context->binding_needed[longjmp_binding] = CTOOL_TRUE;
            continue;
        }
        if (kind == CEMIT_FILE_ASSEMBLY_FABS_MASKS ||
            kind == CEMIT_FILE_ASSEMBLY_EXP_LOG_CONSTANTS) {
            continue;
        }
        if ((kind == CEMIT_FILE_ASSEMBLY_FABS || kind == CEMIT_FILE_ASSEMBLY_FABSF) &&
            (context->fabs_mask_assembly == CTOOL_C_AST_NONE ||
             context->fabs_mask_assembly >= index)) {
            return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                      &assembly->location,
                                      "GNU fabs wrapper requires the exact file-scope mask block");
        }
        if ((kind == CEMIT_FILE_ASSEMBLY_EXP || kind == CEMIT_FILE_ASSEMBLY_EXPF ||
             kind == CEMIT_FILE_ASSEMBLY_LOG || kind == CEMIT_FILE_ASSEMBLY_LOGF) &&
            (context->exp_log_constant_assembly == CTOOL_C_AST_NONE ||
             context->exp_log_constant_assembly >= index)) {
            return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                      &assembly->location,
                                      "GNU exp/log wrapper requires the exact file-scope "
                                      "constant block");
        }
        name = cemit_file_assembly_function_name(kind);
        for (binding = 0u; binding < context->unit->binding_count; binding++) {
            const ctool_c_binding_t *candidate = &context->unit->bindings[binding];
            if (cemit_strings_equal(candidate->name, ctool_string(name)) == CTOOL_TRUE) {
                found = CTOOL_TRUE;
                break;
            }
        }
        if (found == CTOOL_FALSE) {
            return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                      &assembly->location,
                                      "GNU file-scope assembly requires a matching external "
                                      "function declaration");
        }
        {
            const ctool_c_binding_t *candidate = &context->unit->bindings[binding];
            if (candidate->kind != CTOOL_C_BINDING_FUNCTION ||
                candidate->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
                candidate->file_scope_visible != CTOOL_TRUE || candidate->attributes != 0u ||
                context->binding_function_definitions[binding] != CTOOL_C_AST_NONE ||
                cemit_file_assembly_function_type_matches(context, candidate->type, kind) ==
                    CTOOL_FALSE) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU file-scope assembly does not match its external "
                                          "function declaration");
            }
        }
        for (prior = 0u; prior < index; prior++) {
            if (context->file_assembly_bindings[prior] == binding) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU file-scope assembly defines one function twice");
            }
        }
        context->file_assembly_bindings[index] = binding;
        context->binding_needed[binding] = CTOOL_TRUE;
        if (cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_TRUE) {
            const char *callee_name = cemit_file_assembly_cdecl_callee_name(kind);
            ctool_u32 callee_binding;
            ctool_bool callee_found = CTOOL_FALSE;
            for (callee_binding = 0u; callee_binding < context->unit->binding_count;
                 callee_binding++) {
                if (cemit_strings_equal(context->unit->bindings[callee_binding].name,
                                        ctool_string(callee_name)) == CTOOL_TRUE) {
                    callee_found = CTOOL_TRUE;
                    break;
                }
            }
            if (callee_found == CTOOL_FALSE) {
                return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                          &assembly->location,
                                          "GNU cdecl bridge requires a matching external "
                                          "callee declaration");
            }
            {
                const ctool_c_binding_t *callee = &context->unit->bindings[callee_binding];
                if (callee->kind != CTOOL_C_BINDING_FUNCTION ||
                    callee->linkage != CTOOL_C_LINKAGE_EXTERNAL ||
                    callee->file_scope_visible != CTOOL_TRUE ||
                    cemit_file_assembly_function_type_matches(context, callee->type, kind) ==
                        CTOOL_FALSE) {
                    return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL,
                                              &assembly->location,
                                              "GNU cdecl bridge does not match its external "
                                              "callee declaration");
                }
            }
            context->file_assembly_callee_bindings[index] = callee_binding;
            context->binding_needed[callee_binding] = CTOOL_TRUE;
        }
    }
    return CTOOL_OK;
}

static ctool_status_t cemit_finish_file_assembly_x87_result(cemit_context_t *context,
                                                            ctool_u16 width_bits) {
    ctool_u32 byte_count = width_bits == 32u ? 4u : width_bits == 64u ? 8u : 0u;
    ctool_x86_mnemonic_t move = width_bits == 32u ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
    ctool_status_t status;
    if (byte_count == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_reserve_locals(context, byte_count);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 4u, 0, width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_sse_memory(context, move, CTOOL_TRUE, 0u, 4u, 0, width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_add_register_constant(context, 4u, byte_count);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
    }
    return status;
}

static ctool_bool cemit_file_assembly_is_rounding(cemit_file_assembly_kind_t kind) {
    return kind >= CEMIT_FILE_ASSEMBLY_FLOOR && kind <= CEMIT_FILE_ASSEMBLY_TRUNCF ? CTOOL_TRUE
                                                                                   : CTOOL_FALSE;
}

static ctool_bool cemit_file_assembly_is_fmod(cemit_file_assembly_kind_t kind) {
    return kind == CEMIT_FILE_ASSEMBLY_FMOD || kind == CEMIT_FILE_ASSEMBLY_FMODF ? CTOOL_TRUE
                                                                                 : CTOOL_FALSE;
}

static ctool_u16 cemit_file_assembly_rounding_control(cemit_file_assembly_kind_t kind) {
    if (kind == CEMIT_FILE_ASSEMBLY_FLOOR || kind == CEMIT_FILE_ASSEMBLY_FLOORF) {
        return 0x0400u;
    }
    if (kind == CEMIT_FILE_ASSEMBLY_CEIL || kind == CEMIT_FILE_ASSEMBLY_CEILF) {
        return 0x0800u;
    }
    if (kind == CEMIT_FILE_ASSEMBLY_ROUND || kind == CEMIT_FILE_ASSEMBLY_ROUNDF) {
        return 0u;
    }
    if (kind == CEMIT_FILE_ASSEMBLY_TRUNC || kind == CEMIT_FILE_ASSEMBLY_TRUNCF) {
        return 0x0c00u;
    }
    return 0xffffu;
}

static ctool_status_t cemit_emit_file_assembly_rounding_body(cemit_context_t *context,
                                                             cemit_file_assembly_kind_t kind,
                                                             ctool_bool single_precision) {
    ctool_u16 width_bits = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_i32 result_displacement = single_precision == CTOOL_TRUE ? 4 : 0;
    ctool_x86_mnemonic_t move =
        single_precision == CTOOL_TRUE ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
    ctool_u16 control_bits = cemit_file_assembly_rounding_control(kind);
    ctool_status_t status;
    if (cemit_file_assembly_is_rounding(kind) == CTOOL_FALSE || control_bits == 0xffffu) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 4, width_bits);
    if (status == CTOOL_OK) {
        status = cemit_x86_reserve_locals(context, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FNSTCW, 4u, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_TRUE, 0);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_ax_immediate(context, CTOOL_X86_MN_AND, 0xf3ffu);
    }
    if (status == CTOOL_OK && control_bits != 0u) {
        status = cemit_x86_word_ax_immediate(context, CTOOL_X86_MN_OR, control_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_word_stack_ax(context, CTOOL_FALSE, 2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 2);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FRNDINT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_control_memory(context, CTOOL_X86_MN_FLDCW, 4u, 0);
    }
    if (status == CTOOL_OK) {
        status =
            cemit_x86_x87_memory(context, CTOOL_X86_MN_FSTP, 4u, result_displacement, width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_sse_memory(context, move, CTOOL_TRUE, 0u, 4u, result_displacement,
                                      width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_add_register_constant(context, 4u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
    }
    return status;
}

static ctool_status_t cemit_emit_file_assembly_fmod_body(cemit_context_t *context,
                                                         cemit_file_assembly_kind_t kind,
                                                         ctool_bool single_precision) {
    ctool_u16 width_bits = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_u32 repeat_target;
    ctool_u32 repeat_patch;
    ctool_u32 repeat_after;
    ctool_status_t status;
    if (cemit_file_assembly_is_fmod(kind) == CTOOL_FALSE) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u,
                                  single_precision == CTOOL_TRUE ? 8 : 12, width_bits);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 4, width_bits);
    }
    repeat_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FPREM);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FNSTSW, CTOOL_X86_REG_GPR16, 0u, 16u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_word_ax_immediate(context, CTOOL_X86_MN_TEST, 0x0400u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_short_branch(context, CTOOL_X86_MN_JNE, &repeat_patch, &repeat_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_patch_short_branch(context->active_text, repeat_patch, repeat_after,
                                          repeat_target);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    return status == CTOOL_OK ? cemit_finish_file_assembly_x87_result(context, width_bits) : status;
}

static ctool_bool cemit_file_assembly_is_exponential(cemit_file_assembly_kind_t kind) {
    return kind >= CEMIT_FILE_ASSEMBLY_EXP2 && kind <= CEMIT_FILE_ASSEMBLY_EXPF ? CTOOL_TRUE
                                                                                : CTOOL_FALSE;
}

static ctool_bool cemit_file_assembly_is_logarithm(cemit_file_assembly_kind_t kind) {
    return kind >= CEMIT_FILE_ASSEMBLY_LOG2 && kind <= CEMIT_FILE_ASSEMBLY_LOGF ? CTOOL_TRUE
                                                                                : CTOOL_FALSE;
}

static ctool_status_t
cemit_emit_file_assembly_exp_sequence(cemit_context_t *context,
                                      ctool_x86_mnemonic_t fraction_subtract) {
    ctool_status_t status;
    if (fraction_subtract != CTOOL_X86_MN_FSUB && fraction_subtract != CTOOL_X86_MN_FSUBR) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_one_register(context, CTOOL_X86_MN_FLD, CTOOL_X86_REG_X87, 0u, 32u);
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FRNDINT);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, fraction_subtract, CTOOL_X86_REG_X87, 1u,
                                         CTOOL_X86_REG_X87, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FXCH, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_F2XM1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FLD1);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FADDP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FSCALE);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    return status;
}

static ctool_status_t
cemit_emit_file_assembly_exponential_body(cemit_context_t *context, cemit_file_assembly_kind_t kind,
                                          ctool_bool single_precision,
                                          ctool_x86_mnemonic_t fraction_subtract) {
    ctool_u16 width_bits = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_bool natural = kind == CEMIT_FILE_ASSEMBLY_EXP || kind == CEMIT_FILE_ASSEMBLY_EXPF
                             ? CTOOL_TRUE
                             : CTOOL_FALSE;
    ctool_status_t status;
    if (cemit_file_assembly_is_exponential(kind) == CTOOL_FALSE ||
        (natural == CTOOL_TRUE && (context->log2e_constant_symbol == CTOOL_C_AST_NONE ||
                                   context->log2e_constant_symbol >= context->symbol_count))) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 4, width_bits);
    if (status == CTOOL_OK && natural == CTOOL_TRUE) {
        status = cemit_x86_x87_absolute_symbol(context, context->log2e_constant_symbol);
    }
    if (status == CTOOL_OK && natural == CTOOL_TRUE) {
        status = cemit_x86_one_register(context, CTOOL_X86_MN_FMULP, CTOOL_X86_REG_X87, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_emit_file_assembly_exp_sequence(context, fraction_subtract);
    }
    return status == CTOOL_OK ? cemit_finish_file_assembly_x87_result(context, width_bits) : status;
}

static ctool_status_t cemit_emit_file_assembly_logarithm_body(cemit_context_t *context,
                                                              cemit_file_assembly_kind_t kind,
                                                              ctool_bool single_precision) {
    ctool_u16 width_bits = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_bool natural = kind == CEMIT_FILE_ASSEMBLY_LOG || kind == CEMIT_FILE_ASSEMBLY_LOGF
                             ? CTOOL_TRUE
                             : CTOOL_FALSE;
    ctool_status_t status;
    if (cemit_file_assembly_is_logarithm(kind) == CTOOL_FALSE ||
        (natural == CTOOL_TRUE && (context->ln2_constant_symbol == CTOOL_C_AST_NONE ||
                                   context->ln2_constant_symbol >= context->symbol_count))) {
        return CTOOL_ERR_INTERNAL;
    }
    status = natural == CTOOL_TRUE
                 ? cemit_x86_x87_absolute_symbol(context, context->ln2_constant_symbol)
                 : cemit_x86_no_operand(context, CTOOL_X86_MN_FLD1);
    if (status == CTOOL_OK) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 4, width_bits);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FYL2X);
    }
    return status == CTOOL_OK ? cemit_finish_file_assembly_x87_result(context, width_bits) : status;
}

static ctool_status_t cemit_emit_file_assembly_cdecl_bridge_body(cemit_context_t *context,
                                                                 cemit_file_assembly_kind_t kind,
                                                                 ctool_bool single_precision,
                                                                 ctool_u32 callee_symbol) {
    ctool_u32 parameter_count = cemit_file_assembly_parameter_count(kind);
    ctool_u32 scalar_bytes = single_precision == CTOOL_TRUE ? 4u : 8u;
    ctool_u32 argument_bytes;
    ctool_u32 argument_words;
    ctool_u32 word;
    ctool_status_t status = CTOOL_OK;
    if (cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_FALSE ||
        (parameter_count != 1u && parameter_count != 2u) ||
        callee_symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    argument_bytes = parameter_count * scalar_bytes;
    argument_words = argument_bytes / 4u;
    for (word = 0u; status == CTOOL_OK && word < argument_words; word++) {
        status = cemit_x86_push_stack_dword(context, argument_bytes);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_call_symbol(context, callee_symbol);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_add_register_constant(context, 4u, argument_bytes);
    }
    return status == CTOOL_OK ? cemit_finish_file_assembly_x87_result(
                                    context, single_precision == CTOOL_TRUE ? 32u : 64u)
                              : status;
}

static ctool_status_t cemit_emit_file_assembly_body(cemit_context_t *context,
                                                    cemit_file_assembly_kind_t kind,
                                                    ctool_u32 callee_symbol,
                                                    ctool_x86_mnemonic_t fraction_subtract) {
    ctool_bool single_precision = (((ctool_u32)kind - 1u) & 1u) != 0u ? CTOOL_TRUE : CTOOL_FALSE;
    ctool_u16 width_bits = single_precision == CTOOL_TRUE ? 32u : 64u;
    ctool_x86_mnemonic_t move =
        single_precision == CTOOL_TRUE ? CTOOL_X86_MN_MOVSS : CTOOL_X86_MN_MOVSD;
    ctool_status_t status;
    if (cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_TRUE) {
        return cemit_emit_file_assembly_cdecl_bridge_body(context, kind, single_precision,
                                                          callee_symbol);
    }
    if (callee_symbol != CTOOL_C_AST_NONE) {
        return CTOOL_ERR_INTERNAL;
    }
    if (kind == CEMIT_FILE_ASSEMBLY_FABS || kind == CEMIT_FILE_ASSEMBLY_FABSF) {
        ctool_u32 mask_symbol = kind == CEMIT_FILE_ASSEMBLY_FABSF ? context->fabs_mask_s_symbol
                                                                  : context->fabs_mask_d_symbol;
        ctool_x86_mnemonic_t bitwise_and =
            kind == CEMIT_FILE_ASSEMBLY_FABSF ? CTOOL_X86_MN_ANDPS : CTOOL_X86_MN_ANDPD;
        if (mask_symbol == CTOOL_C_AST_NONE || mask_symbol >= context->symbol_count) {
            return CTOOL_ERR_INTERNAL;
        }
        status = cemit_x86_sse_memory(context, move, CTOOL_TRUE, 0u, 4u, 4, width_bits);
        if (status == CTOOL_OK) {
            status = cemit_x86_sse_absolute_mask(context, bitwise_and, mask_symbol);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
        }
        return status;
    }
    if (cemit_file_assembly_is_rounding(kind) == CTOOL_TRUE) {
        return cemit_emit_file_assembly_rounding_body(context, kind, single_precision);
    }
    if (cemit_file_assembly_is_fmod(kind) == CTOOL_TRUE) {
        return cemit_emit_file_assembly_fmod_body(context, kind, single_precision);
    }
    if (cemit_file_assembly_is_exponential(kind) == CTOOL_TRUE) {
        return cemit_emit_file_assembly_exponential_body(context, kind, single_precision,
                                                         fraction_subtract);
    }
    if (cemit_file_assembly_is_logarithm(kind) == CTOOL_TRUE) {
        return cemit_emit_file_assembly_logarithm_body(context, kind, single_precision);
    }
    if (kind == CEMIT_FILE_ASSEMBLY_SQRT || kind == CEMIT_FILE_ASSEMBLY_SQRTF) {
        ctool_x86_mnemonic_t square_root =
            single_precision == CTOOL_TRUE ? CTOOL_X86_MN_SQRTSS : CTOOL_X86_MN_SQRTSD;
        status = cemit_x86_sse_memory(context, move, CTOOL_TRUE, 0u, 4u, 4, width_bits);
        if (status == CTOOL_OK) {
            status = cemit_x86_two_registers(context, square_root, CTOOL_X86_REG_XMM, 0u,
                                             CTOOL_X86_REG_XMM, 0u, width_bits);
        }
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
        }
        return status;
    }
    if (kind <= CEMIT_FILE_ASSEMBLY_NONE || kind >= CEMIT_FILE_ASSEMBLY_COUNT) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u, 4, width_bits);
    if (status == CTOOL_OK &&
        (kind == CEMIT_FILE_ASSEMBLY_ATAN2 || kind == CEMIT_FILE_ASSEMBLY_ATAN2F)) {
        status = cemit_x86_x87_memory(context, CTOOL_X86_MN_FLD, 4u,
                                      single_precision == CTOOL_TRUE ? 8 : 12, width_bits);
    }
    if (status == CTOOL_OK &&
        (kind == CEMIT_FILE_ASSEMBLY_SIN || kind == CEMIT_FILE_ASSEMBLY_SINF)) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FSIN);
    } else if (status == CTOOL_OK &&
               (kind == CEMIT_FILE_ASSEMBLY_COS || kind == CEMIT_FILE_ASSEMBLY_COSF)) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FCOS);
    } else if (status == CTOOL_OK &&
               (kind == CEMIT_FILE_ASSEMBLY_TAN || kind == CEMIT_FILE_ASSEMBLY_TANF)) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FPTAN);
        if (status == CTOOL_OK) {
            status = cemit_x86_one_register(context, CTOOL_X86_MN_FSTP, CTOOL_X86_REG_X87, 0u, 32u);
        }
    } else if (status == CTOOL_OK &&
               (kind == CEMIT_FILE_ASSEMBLY_ATAN || kind == CEMIT_FILE_ASSEMBLY_ATANF)) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FLD1);
        if (status == CTOOL_OK) {
            status = cemit_x86_no_operand(context, CTOOL_X86_MN_FPATAN);
        }
    } else if (status == CTOOL_OK &&
               (kind == CEMIT_FILE_ASSEMBLY_ATAN2 || kind == CEMIT_FILE_ASSEMBLY_ATAN2F)) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_FPATAN);
    } else if (status == CTOOL_OK) {
        return CTOOL_ERR_INTERNAL;
    }
    return status == CTOOL_OK ? cemit_finish_file_assembly_x87_result(context, width_bits) : status;
}

static ctool_status_t cemit_place_fabs_masks(cemit_context_t *context) {
    static const ctool_u8 bytes[] = {0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0x7fu,
                                     0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0xffu, 0x7fu,
                                     0xffu, 0xffu, 0xffu, 0x7fu, 0xffu, 0xffu, 0xffu, 0x7fu,
                                     0xffu, 0xffu, 0xffu, 0x7fu, 0xffu, 0xffu, 0xffu, 0x7fu};
    ctool_elf32_symbol_spec_t *mask_d;
    ctool_elf32_symbol_spec_t *mask_s;
    ctool_u32 start;
    ctool_status_t status;
    if (context->fabs_mask_d_symbol >= context->symbol_count ||
        context->fabs_mask_s_symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    mask_d = &context->symbols[context->fabs_mask_d_symbol];
    mask_s = &context->symbols[context->fabs_mask_s_symbol];
    if (cemit_strings_equal(mask_d->name, ctool_string("fabs_mask_d")) == CTOOL_FALSE ||
        cemit_strings_equal(mask_s->name, ctool_string("fabs_mask_s")) == CTOOL_FALSE ||
        mask_d->binding != CTOOL_ELF32_BIND_LOCAL || mask_s->binding != CTOOL_ELF32_BIND_LOCAL ||
        mask_d->type != CTOOL_ELF32_SYMBOL_NOTYPE || mask_s->type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        mask_d->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        mask_s->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        mask_d->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        mask_s->placement != CTOOL_ELF32_SYMBOL_UNDEFINED) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_align_buffer(context, CEMIT_SECTION_RODATA, 16u);
    if (status == CTOOL_OK) {
        status = cemit_raise_section_alignment(context, CEMIT_SECTION_RODATA, 16u);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    start = ctool_buffer_view(context->rodata).size;
    if (start > 0xffffffffu - (ctool_u32)sizeof(bytes)) {
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_buffer_append(context->rodata, ctool_bytes(bytes, (ctool_u32)sizeof(bytes)));
    if (status != CTOOL_OK) {
        return status;
    }
    mask_d->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    mask_d->section = CEMIT_SECTION_RODATA;
    mask_d->value = start;
    mask_d->size = 0u;
    mask_d->alignment = 0u;
    mask_s->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    mask_s->section = CEMIT_SECTION_RODATA;
    mask_s->value = start + 16u;
    mask_s->size = 0u;
    mask_s->alignment = 0u;
    return CTOOL_OK;
}

static ctool_status_t cemit_place_exp_log_constants(cemit_context_t *context) {
    static const ctool_u8 bytes[] = {0xfeu, 0x82u, 0x2bu, 0x65u, 0x47u, 0x15u, 0xf7u, 0x3fu,
                                     0xefu, 0x39u, 0xfau, 0xfeu, 0x42u, 0x2eu, 0xe6u, 0x3fu};
    ctool_elf32_symbol_spec_t *log2e;
    ctool_elf32_symbol_spec_t *ln2;
    ctool_u32 start;
    ctool_status_t status;
    if (context->log2e_constant_symbol >= context->symbol_count ||
        context->ln2_constant_symbol >= context->symbol_count) {
        return CTOOL_ERR_INTERNAL;
    }
    log2e = &context->symbols[context->log2e_constant_symbol];
    ln2 = &context->symbols[context->ln2_constant_symbol];
    if (cemit_strings_equal(log2e->name, ctool_string("libm_log2e_const")) == CTOOL_FALSE ||
        cemit_strings_equal(ln2->name, ctool_string("libm_ln2_const")) == CTOOL_FALSE ||
        log2e->binding != CTOOL_ELF32_BIND_LOCAL || ln2->binding != CTOOL_ELF32_BIND_LOCAL ||
        log2e->type != CTOOL_ELF32_SYMBOL_NOTYPE || ln2->type != CTOOL_ELF32_SYMBOL_NOTYPE ||
        log2e->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        ln2->visibility != CTOOL_ELF32_VIS_DEFAULT ||
        log2e->placement != CTOOL_ELF32_SYMBOL_UNDEFINED ||
        ln2->placement != CTOOL_ELF32_SYMBOL_UNDEFINED) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_align_buffer(context, CEMIT_SECTION_RODATA, 8u);
    if (status == CTOOL_OK) {
        status = cemit_raise_section_alignment(context, CEMIT_SECTION_RODATA, 8u);
    }
    if (status != CTOOL_OK) {
        return status;
    }
    start = ctool_buffer_view(context->rodata).size;
    if (start > 0xffffffffu - (ctool_u32)sizeof(bytes)) {
        return CTOOL_ERR_OVERFLOW;
    }
    status = ctool_buffer_append(context->rodata, ctool_bytes(bytes, (ctool_u32)sizeof(bytes)));
    if (status != CTOOL_OK) {
        return status;
    }
    log2e->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    log2e->section = CEMIT_SECTION_RODATA;
    log2e->value = start;
    log2e->size = 0u;
    log2e->alignment = 0u;
    ln2->placement = CTOOL_ELF32_SYMBOL_DEFINED;
    ln2->section = CEMIT_SECTION_RODATA;
    ln2->value = start + 8u;
    ln2->size = 0u;
    ln2->alignment = 0u;
    return CTOOL_OK;
}

static ctool_status_t cemit_emit_dglibc_setjmp_body(cemit_context_t *context, ctool_bool legacy) {
    static const ctool_u8 saved_registers[] = {3u, 6u, 7u, 5u};
    ctool_u32 index;
    ctool_status_t status = cemit_x86_load_stack(context, 0u, 4u);
    for (index = 0u; status == CTOOL_OK && index < (ctool_u32)sizeof(saved_registers); index++) {
        status = cemit_x86_store_register_at_register_offset(context, 0u, index * 4u,
                                                             saved_registers[index]);
    }
    if (status == CTOOL_OK && legacy == CTOOL_TRUE) {
        status = cemit_x86_store_register_at_register_offset(context, 0u, 16u, 4u);
    } else if (status == CTOOL_OK) {
        status = cemit_x86_lea_stack(context, 1u, 4u);
        if (status == CTOOL_OK) {
            status = cemit_x86_store_register_at_register_offset(context, 0u, 16u, 1u);
        }
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 1u, 0u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_store_register_at_register_offset(context, 0u, 20u, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_XOR, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 0u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_no_operand(context, CTOOL_X86_MN_RET);
    }
    return status;
}

static ctool_status_t cemit_emit_dglibc_longjmp_body(cemit_context_t *context) {
    static const ctool_u8 restored_registers[] = {3u, 6u, 7u, 5u, 4u, 2u};
    ctool_u32 nonzero_patch = 0u;
    ctool_u32 nonzero_after = 0u;
    ctool_u32 nonzero_target;
    ctool_u32 index;
    ctool_status_t status = cemit_x86_load_stack(context, 0u, 4u);
    if (status == CTOOL_OK) {
        status = cemit_x86_load_stack(context, 1u, 8u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_TEST, CTOOL_X86_REG_GPR32, 1u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_short_branch(context, CTOOL_X86_MN_JNE, &nonzero_patch, &nonzero_after);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_move_register_constant(context, 1u, 1u);
    }
    nonzero_target = ctool_buffer_view(context->active_text).size;
    if (status == CTOOL_OK) {
        status = cemit_patch_short_branch(context->active_text, nonzero_patch, nonzero_after,
                                          nonzero_target);
    }
    for (index = 0u; status == CTOOL_OK && index < (ctool_u32)sizeof(restored_registers); index++) {
        status = cemit_x86_load_register_at_register_compact(context, restored_registers[index], 0u,
                                                             index * 4u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_two_registers(context, CTOOL_X86_MN_MOV, CTOOL_X86_REG_GPR32, 0u,
                                         CTOOL_X86_REG_GPR32, 1u, 32u);
    }
    if (status == CTOOL_OK) {
        status = cemit_x86_jump_register(context, 2u);
    }
    return status;
}

static ctool_status_t cemit_define_file_assembly_function(cemit_context_t *context,
                                                          ctool_u32 binding, ctool_u32 start,
                                                          ctool_u32 size,
                                                          const ctool_c_pp_location_t *location) {
    ctool_u32 symbol_index;
    ctool_status_t status = cemit_ensure_binding_symbol(context, binding, &symbol_index);
    if (status != CTOOL_OK) {
        return status;
    }
    if (symbol_index >= context->symbol_count ||
        context->symbols[symbol_index].placement != CTOOL_ELF32_SYMBOL_UNDEFINED) {
        return cemit_emit_failure(context, CTOOL_ERR_INPUT, CTOOL_C_EMIT_DIAG_SYMBOL, location,
                                  "GNU file-scope assembly defines one function twice");
    }
    context->symbols[symbol_index].placement = CTOOL_ELF32_SYMBOL_DEFINED;
    context->symbols[symbol_index].section = CEMIT_SECTION_TEXT;
    context->symbols[symbol_index].value = start;
    context->symbols[symbol_index].size = size;
    context->symbols[symbol_index].alignment = 0u;
    return CTOOL_OK;
}

static ctool_status_t cemit_place_dglibc_jumps(cemit_context_t *context,
                                               const ctool_c_assembly_t *assembly,
                                               ctool_u32 setjmp_binding,
                                               ctool_u32 longjmp_binding) {
    ctool_u32 setjmp_start;
    ctool_u32 setjmp_size;
    ctool_u32 longjmp_start;
    ctool_u32 longjmp_size;
    ctool_status_t status;
    if (setjmp_binding >= context->unit->binding_count ||
        longjmp_binding >= context->unit->binding_count) {
        return cemit_invalid_unit(context, &assembly->location);
    }
    context->active_text = context->text;
    context->active_text_section = CEMIT_SECTION_TEXT;
    setjmp_start = ctool_buffer_view(context->text).size;
    status = cemit_emit_dglibc_setjmp_body(
        context, cemit_dglibc_legacy_template_equal(assembly->template_text));
    setjmp_size = ctool_buffer_view(context->text).size - setjmp_start;
    longjmp_start = ctool_buffer_view(context->text).size;
    if (status == CTOOL_OK) {
        status = cemit_emit_dglibc_longjmp_body(context);
    }
    longjmp_size = ctool_buffer_view(context->text).size - longjmp_start;
    if (status == CTOOL_OK && (setjmp_size == 0u || longjmp_size == 0u)) {
        status = CTOOL_ERR_INTERNAL;
    }
    if (status == CTOOL_OK) {
        status = cemit_raise_section_alignment(context, CEMIT_SECTION_TEXT, 1u);
    }
    if (status == CTOOL_OK) {
        status = cemit_define_file_assembly_function(context, setjmp_binding, setjmp_start,
                                                     setjmp_size, &assembly->location);
    }
    if (status == CTOOL_OK) {
        status = cemit_define_file_assembly_function(context, longjmp_binding, longjmp_start,
                                                     longjmp_size, &assembly->location);
    }
    return status;
}

ctool_status_t cemit_place_file_assembly(cemit_context_t *context, ctool_u32 index) {
    const ctool_c_assembly_t *assembly;
    cemit_file_assembly_kind_t kind;
    ctool_u32 binding;
    ctool_u32 callee_binding;
    ctool_u32 callee_symbol = CTOOL_C_AST_NONE;
    ctool_u32 start;
    ctool_u32 size;
    ctool_status_t status;
    if (index >= context->ir.file_assembly_count ||
        context->ir.file_assemblies[index] >= context->unit->file_assembly_count ||
        context->file_assembly_bindings == (ctool_u32 *)0 ||
        context->file_assembly_callee_bindings == (ctool_u32 *)0 ||
        context->file_assembly_kinds == (ctool_u32 *)0) {
        return cemit_invalid_unit(context, (const ctool_c_pp_location_t *)0);
    }
    assembly = &context->unit->file_assemblies[context->ir.file_assemblies[index]];
    kind = (cemit_file_assembly_kind_t)context->file_assembly_kinds[index];
    if (kind <= CEMIT_FILE_ASSEMBLY_NONE || kind >= CEMIT_FILE_ASSEMBLY_COUNT) {
        return cemit_invalid_unit(context, &assembly->location);
    }
    binding = context->file_assembly_bindings[index];
    callee_binding = context->file_assembly_callee_bindings[index];
    if (kind == CEMIT_FILE_ASSEMBLY_FABS_MASKS) {
        if (binding != CTOOL_C_AST_NONE || callee_binding != CTOOL_C_AST_NONE ||
            context->fabs_mask_assembly != index) {
            return cemit_invalid_unit(context, &assembly->location);
        }
        return cemit_place_fabs_masks(context);
    }
    if (kind == CEMIT_FILE_ASSEMBLY_EXP_LOG_CONSTANTS) {
        if (binding != CTOOL_C_AST_NONE || callee_binding != CTOOL_C_AST_NONE ||
            context->exp_log_constant_assembly != index) {
            return cemit_invalid_unit(context, &assembly->location);
        }
        return cemit_place_exp_log_constants(context);
    }
    if (kind == CEMIT_FILE_ASSEMBLY_DGLIBC_JUMPS) {
        return cemit_place_dglibc_jumps(context, assembly, binding, callee_binding);
    }
    if (binding >= context->unit->binding_count) {
        return cemit_invalid_unit(context, &assembly->location);
    }
    if (cemit_file_assembly_is_cdecl_bridge(kind) == CTOOL_TRUE) {
        if (callee_binding >= context->unit->binding_count) {
            return cemit_invalid_unit(context, &assembly->location);
        }
        status = cemit_ensure_binding_symbol(context, callee_binding, &callee_symbol);
        if (status != CTOOL_OK) {
            return status;
        }
    } else if (callee_binding != CTOOL_C_AST_NONE) {
        return cemit_invalid_unit(context, &assembly->location);
    }
    context->active_text = context->text;
    context->active_text_section = CEMIT_SECTION_TEXT;
    start = ctool_buffer_view(context->text).size;
    status = cemit_emit_file_assembly_body(
        context, kind, callee_symbol,
        cemit_x87_fraction_template_is_corrected(assembly->template_text) == CTOOL_TRUE
            ? CTOOL_X86_MN_FSUB
            : CTOOL_X86_MN_FSUBR);
    if (status != CTOOL_OK) {
        return status;
    }
    size = ctool_buffer_view(context->text).size - start;
    if (size == 0u) {
        return CTOOL_ERR_INTERNAL;
    }
    status = cemit_raise_section_alignment(context, CEMIT_SECTION_TEXT, 1u);
    if (status != CTOOL_OK) {
        return status;
    }
    return cemit_define_file_assembly_function(context, binding, start, size, &assembly->location);
}
