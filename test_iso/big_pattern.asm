; @file big_pattern.asm
; @brief Fill two ISO sectors with a repeating byte sequence.
;
; Assemble flat data in 32-bit mode at origin zero. Only the low byte of
; each offset goes into the image. There is no entry point.

BITS 32
ORG 0

; Feature 17 reads across ISO sectors and checks this repeating byte lane.
times 4096 db $
