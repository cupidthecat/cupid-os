; @file bad-code.asm
; @brief Feed CupidDis an incomplete two-byte opcode.
;
; The 32-bit text section ends after the 0x0f prefix. This fixture is for
; disassembly only and has no entry point.

[BITS 32]
section .text
db 0x0f
