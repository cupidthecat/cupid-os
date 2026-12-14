; @file final_path_start.asm
; @brief Look up the final wide path for an open Windows handle.
;
; Pass the handle, buffer, character count and flags from the 32-bit caller
; stack to GetFinalPathNameByHandleW. Leave its result in EAX.

[BITS 32]

extern __imp_GetFinalPathNameByHandleW
global cupid_windows_get_final_path_name_by_handle_wide:function

section .text

cupid_windows_get_final_path_name_by_handle_wide:
 push ebp
 mov ebp, esp
 push dword [ebp + 20]
 push dword [ebp + 16]
 push dword [ebp + 12]
 push dword [ebp + 8]
 call dword [__imp_GetFinalPathNameByHandleW]
 mov esp, ebp
 pop ebp
 ret
