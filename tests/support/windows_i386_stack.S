# @file windows_i386_stack.S
# @brief Call the i386 oracle target on a separate stack.
#
# The 32-bit caller supplies the target and stack top. Save EBX, ESI and
# EDI, align ESP and reset the x87 state. The target must preserve EBP so
# the wrapper can restore the caller stack and return its result in EAX.

.text
.globl _native_execute
_native_execute:
  pushl %ebp
  movl %esp, %ebp
  pushl %ebx
  pushl %esi
  pushl %edi
  movl 8(%ebp), %eax
  movl 12(%ebp), %esp
  andl $-16, %esp
  fninit
  call *%eax
  leal -12(%ebp), %esp
  popl %edi
  popl %esi
  popl %ebx
  popl %ebp
  ret
