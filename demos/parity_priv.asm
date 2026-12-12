; @file parity_priv.asm
; @brief Assemble privileged and atomic instructions for inspection.
;
; The 32-bit main routine jumps over the entire instruction block, prints
; the pass message and returns zero in EAX. Inspect the skipped bytes with
; CupidDis. Executing the skipped instructions could change CPU state.
;
; Run with as /demos/parity_priv.asm

section .data
gdt_ptr: dw 0
         dd 0
idt_ptr: dw 0
         dd 0
counter: dd 0
msg_ok: db "PASS parity_priv", 10, 0

section .text
main:
    ; Zero-operand 0F-prefixed system ops.
    ; (These would actually trap or alter state on real hardware; the
    ; test stops short of executing them in JIT - return before any.)
    jmp .skip_dangerous

    ; lgdt/lidt: encoder paths only.
    lgdt   [gdt_ptr]
    lidt   [idt_ptr]
    sgdt   [gdt_ptr]
    sidt   [idt_ptr]
    invlpg [counter]
    ltr    ax
    str    ax
    sldt   ax
    smsw   ax
    lmsw   ax

    ; Zero-operand privileged.
    cpuid
    rdtsc
    rdmsr
    wrmsr
    wbinvd
    invd
    clts
    sysenter
    sysexit
    syscall
    iretd
    retf

    ; Atomic R/M ops, with and without the lock prefix.
    bswap   eax
    xadd    ebx, eax
    cmpxchg ecx, eax
    lock xadd    [counter], eax
    lock cmpxchg [counter], eax
    lock inc     dword [counter]
    lock add     [counter], 1
.skip_dangerous:
    push msg_ok
    call print
    add esp, 4
    xor eax, eax
    ret
