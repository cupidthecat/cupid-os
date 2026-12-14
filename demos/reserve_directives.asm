; @file reserve_directives.asm
; @brief Show the sizes of resw and resd allocations.
;
; The 32-bit main routine subtracts label addresses in EAX and pushes the
; differences for print_int. Four words occupy eight bytes and three
; doublewords occupy twelve.
;
; Run with as /demos/reserve_directives.asm

section .data
    msg_w    db "resw bytes = ", 0
    msg_d    db "resd bytes = ", 0
    newline  db 10, 0

    wbuf     resw 4      ; 8 bytes
    dbuf     resd 3      ; 12 bytes
    endmark  db 0

section .text

main:
    ; Print size of wbuf region: dbuf - wbuf = 8
    push msg_w
    call print
    add  esp, 4

    mov  eax, dbuf
    sub  eax, wbuf
    push eax
    call print_int
    add  esp, 4
    push newline
    call print
    add  esp, 4

    ; Print size of dbuf region: endmark - dbuf = 12
    push msg_d
    call print
    add  esp, 4

    mov  eax, endmark
    sub  eax, dbuf
    push eax
    call print_int
    add  esp, 4
    push newline
    call print
    add  esp, 4

    ret
