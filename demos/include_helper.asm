; @file include_helper.asm
; @brief Provide the entry point and message for include_feature.asm.
;
; The 32-bit main routine calls print_include_message. The helper pushes the
; message address for print and restores ESP before returning.

section .data
    inc_msg db "%include demo loaded successfully", 10, 0

section .text

main:
    call print_include_message
    ret

print_include_message:
    push inc_msg
    call print
    add  esp, 4
    ret
