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
