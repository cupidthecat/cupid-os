; @file isr.asm
; @brief Dispatch i386 interrupts and exceptions to the kernel handlers.
;
; Enter in 32-bit protected mode with the CPU interrupt frame on the stack.
; The common stubs pass a register frame to C and keep GS local to the CPU.
; After leaving interrupt context they check for a pending reschedule, then
; discard the vector and error code before IRET. FPU traps pass EIP directly.
; load_idt takes a pointer to the descriptor on the caller's stack.
[BITS 32]
extern isr_handler
extern irq_handler
extern percpu_interrupt_enter
extern percpu_interrupt_leave
extern process_reschedule_if_pending
extern fpu_nm_handler
extern fpu_mf_handler
extern fpu_xf_handler

; Export symbols
global isr0:function
global isr1:function
global load_idt:function
global isr2:function
global isr3:function
global isr4:function
global isr5:function
global isr6:function
global isr7:function
global isr8:function
global isr13:function
global isr14:function
global isr_fpu_nm:function
global isr_fpu_mf:function
global isr_fpu_xf:function

; Export IRQ symbols
global irq0:function
global irq1:function
global irq2:function
global irq3:function
global irq4:function
global irq5:function
global irq6:function
global irq7:function
global irq8:function
global irq9:function
global irq10:function
global irq11:function
global irq12:function
global irq13:function
global irq14:function
global irq15:function

; Common ISR stub that saves processor state
isr_common_stub:
    pusha           ; Pushes edi,esi,ebp,esp,ebx,edx,ecx,eax
    push ds
    push es
    push fs
    push gs

    ; Load the flat kernel data selector for ordinary C data accesses.  GS is
    ; the live per-CPU selector used by this_cpu() and must remain intact while
    ; the C handler runs (for example, when an IRQ-side serial write takes the
    ; BKL).  Exit discards the diagnostic slot because GS belongs to the CPU.
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax

    call percpu_interrupt_enter

    push esp    ; Push pointer to registers struct as parameter

    call isr_handler

    add esp, 4  ; Remove pushed parameter

    ; Generic interrupt C code may release the outer BKL, but scheduling there
    ; would migrate a half-finished interrupt frame before handler completion.
    ; Leave interrupt context first, then consume the pending request at this
    ; explicit suspension point.
    call percpu_interrupt_leave
    call process_reschedule_if_pending

    ; GS is CPU-local state, not process state.  A suspended frame may resume
    ; on another CPU, so discard the saved diagnostic slot instead of loading
    ; the originating CPU's selector into the destination CPU.
    add esp, 4
    pop fs
    pop es
    pop ds
    popa
    add esp, 8
    iret

; Common IRQ stub that saves processor state
irq_common_stub:
    pusha                   ; Pushes edi,esi,ebp,esp,ebx,edx,ecx,eax

    push ds
    push es
    push fs
    push gs

    ; Keep the incoming per-CPU GS active across the C handler.  Replacing it
    ; with the flat data selector makes GS:0 read low memory and turns the
    ; first this_cpu() call into a recursive page fault.
    mov ax, 0x10           ; Load kernel data segment
    mov ds, ax
    mov es, ax
    mov fs, ax

    call percpu_interrupt_enter

    push esp               ; Push pointer to stack structure as argument

    call irq_handler       ; Call C handler

    add esp, 4             ; Remove pushed stack pointer

    ; irq_handler acknowledges the local APIC before it returns.  Only now may
    ; a pending request suspend and migrate this interrupt frame.
    call percpu_interrupt_leave
    call process_reschedule_if_pending

    add esp, 4             ; Discard saved GS; keep this CPU's selector live
    pop fs
    pop es
    pop ds

    popa                   ; Restore registers
    add esp, 8             ; Clean up pushed error code and IRQ number
    iret                   ; Return from interrupt

; Add all ISR handlers
isr0:
    cli
    push byte 0     ; Push dummy error code
    push byte 0     ; Push interrupt number
    jmp isr_common_stub

isr1:
    cli
    push byte 0
    push byte 1
    jmp isr_common_stub

isr2:
    cli
    push byte 0
    push byte 2
    jmp isr_common_stub

isr3:
    cli
    push byte 0
    push byte 3
    jmp isr_common_stub

isr4:
    cli
    push byte 0
    push byte 4
    jmp isr_common_stub

isr5:
    cli
    push byte 0
    push byte 5
    jmp isr_common_stub

isr6:
    cli
    push byte 0
    push byte 6
    jmp isr_common_stub

isr7:
    cli
    push byte 0
    push byte 7
    jmp isr_common_stub

isr8:
    cli
    ; Note: Double fault pushes an error code
    push byte 8
    jmp isr_common_stub

isr13:
    cli
    ; General protection fault pushes an error code
    push byte 13
    jmp isr_common_stub

isr14:
    cli
    ; Page fault pushes an error code
    push byte 14
    jmp isr_common_stub

; IRQ handlers
irq0:
    cli
    push byte 0
    push byte 32
    jmp irq_common_stub

irq1:
    cli
    push byte 0
    push byte 33
    jmp irq_common_stub

irq2:
    cli
    push byte 0
    push byte 34
    jmp irq_common_stub

irq3:
    cli
    push byte 0
    push byte 35
    jmp irq_common_stub

irq4:
    cli
    push byte 0
    push byte 36
    jmp irq_common_stub

irq5:
    cli
    push byte 0
    push byte 37
    jmp irq_common_stub

irq6:
    cli
    push byte 0
    push byte 38
    jmp irq_common_stub

irq7:
    cli
    push byte 0
    push byte 39
    jmp irq_common_stub

irq8:
    cli
    push byte 0
    push byte 40
    jmp irq_common_stub

irq9:
    cli
    push byte 0
    push byte 41
    jmp irq_common_stub

irq10:
    cli
    push byte 0
    push byte 42
    jmp irq_common_stub

irq11:
    cli
    push byte 0
    push byte 43
    jmp irq_common_stub

irq12:
    cli
    push byte 0
    push byte 44
    jmp irq_common_stub

irq13:
    cli
    push byte 0
    push byte 45
    jmp irq_common_stub

irq14:
    cli
    push byte 0
    push byte 46
    jmp irq_common_stub

irq15:
    cli
    push byte 0
    push byte 47
    jmp irq_common_stub

; FPU exception stubs (vectors 7 #NM, 16 #MF, 19 #XF).
; The CPU does NOT push an error code for any of these, so at entry
; the stack top is the saved EIP. After pusha (8 regs * 4 = 32 bytes),
; [esp + 32] addresses that saved EIP, which is passed to the C handler.
; All three C handlers call panic_fpu which is noreturn (halts), but we
; still restore state and iret for defensiveness in case panic returns.
isr_fpu_nm:
    pusha
    mov eax, [esp + 32]
    push eax
    call fpu_nm_handler
    add esp, 4
    popa
    iret

isr_fpu_mf:
    pusha
    mov eax, [esp + 32]
    push eax
    call fpu_mf_handler
    add esp, 4
    popa
    iret

isr_fpu_xf:
    pusha
    mov eax, [esp + 32]
    push eax
    call fpu_xf_handler
    add esp, 4
    popa
    iret

; Load IDT
load_idt:
    mov eax, [esp + 4]  ; Get pointer to IDT
    lidt [eax]          ; Load IDT
    ret
