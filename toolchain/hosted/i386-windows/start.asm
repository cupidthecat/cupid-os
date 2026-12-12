; @file start.asm
; @brief Run a 32-bit Windows program with a no-argument main.
;
; Clear the direction flag, align ESP to 16 bytes and pass the return value
; in EAX to ExitProcess. The stdout helper takes a buffer and length on the
; stack and returns the number of bytes written or zero on failure.

[BITS 32]

extern main
extern __imp_ExitProcess
extern __imp_GetStdHandle
extern __imp_WriteFile

global _start:function
global cupid_windows_write_stdout:function

section .text

_start:
 cld
 and esp, 0xfffffff0
 call main
 push eax
 call dword [__imp_ExitProcess]
 hlt

cupid_windows_write_stdout:
 push ebp
 mov ebp, esp
 sub esp, 4
 push dword -11
 call dword [__imp_GetStdHandle]
 push dword 0
 lea ecx, [ebp - 4]
 push ecx
 push dword [ebp + 12]
 push dword [ebp + 8]
 push eax
 call dword [__imp_WriteFile]
 test eax, eax
 jz cupid_windows_write_failed
 mov eax, [ebp - 4]
 mov esp, ebp
 pop ebp
 ret

cupid_windows_write_failed:
 xor eax, eax
 mov esp, ebp
 pop ebp
 ret
