; @file generation_clock.asm
; @brief Read the Windows tick count and pause between generation checks.
;
; The 32-bit tick wrapper returns GetTickCount64 in EDX:EAX. The pause
; wrapper passes the caller-supplied millisecond count from the stack to
; Sleep.

[BITS 32]

extern __imp_GetTickCount64
extern __imp_Sleep
global cupid_windows_generation_ticks:function
global cupid_windows_generation_pause:function

section .text

cupid_windows_generation_ticks:
 call dword [__imp_GetTickCount64]
 ret

cupid_windows_generation_pause:
 push dword [esp + 4]
 call dword [__imp_Sleep]
 ret
