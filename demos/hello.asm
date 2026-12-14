; @file hello.asm
; @brief Print a greeting through the CupidASM kernel binding.
;
; The 32-bit JIT enters main. It pushes the string address, calls print,
; removes the argument from the stack and returns.
;
; Run with as /demos/hello.asm

section .data
    msg db "Hello from CupidASM!", 10, 0

section .text

main:
    push msg
    call print
    add  esp, 4
    ret
