; @file raster_i386.asm
; @brief Draw indexed Doom pixels and perform fixed-point arithmetic.
;
; Use the 32-bit kernel cdecl ABI. Callers pass clipped spans and columns
; on the stack and supply the palette for doubled RGBA output. The math
; routines return 16.16 values in EAX. The caller checks division bounds.
[BITS 32]
section .text

global doom_expand_rgba2x:function
global doom_raster_column:function
global doom_raster_span:function
global doom_fixed_multiply:function
global doom_fixed_divide_in_range:function

doom_expand_rgba2x:
    push ebp
    push ebx
    push esi
    push edi
    mov edi, [esp+20]        ; destination
    mov esi, [esp+24]        ; source
    mov edx, [esp+28]        ; palette
    mov ebp, [esp+32]        ; source width
    mov ebx, [esp+36]        ; source height
    test ebp, ebp
    jle .done
    test ebx, ebx
    jle .done
    shl ebp, 3              ; bytes in one expanded output row
.row:
    mov ecx, [esp+32]
.pixel:
    movzx eax, byte [esi]
    mov eax, [edx+eax*4]
    mov [edi], eax
    mov [edi+4], eax
    mov [edi+ebp], eax
    mov [edi+ebp+4], eax
    inc esi
    add edi, 8
    dec ecx
    jnz .pixel
    add edi, ebp
    dec ebx
    jnz .row
.done:
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

doom_raster_column:
    push ebp
    push ebx
    push esi
    push edi
    mov edi, [esp+20]       ; destination
    mov esi, [esp+24]       ; texture
    mov ebp, [esp+28]       ; light table
    mov eax, [esp+32]       ; 16.16 texture position
    mov ebx, [esp+36]       ; 16.16 texture step
    mov ecx, [esp+44]       ; pixel count
    test ecx, ecx
    jle .done
.pixel:
    mov edx, eax
    shr edx, 16
    and edx, 127
    movzx edx, byte [esi+edx]
    mov dl, [ebp+edx]
    mov [edi], dl
    add edi, [esp+40]       ; screen stride
    add eax, ebx
    dec ecx
    jnz .pixel
.done:
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

doom_raster_span:
    push ebp
    push ebx
    push esi
    push edi
    mov edi, [esp+20]       ; destination
    mov esi, [esp+24]       ; texture
    mov ebp, [esp+28]       ; light table
    mov eax, [esp+32]       ; packed 6.10 texture coordinates
    mov ebx, [esp+36]       ; packed 6.10 texture step
    mov ecx, [esp+40]       ; pixel count
    test ecx, ecx
    jle .done
    add ecx, edi           ; compare against the end of the destination
    push ecx
.pixel:
    mov edx, eax
    mov ecx, eax
    shr edx, 4
    shr ecx, 26
    and edx, 0x0fc0
    or edx, ecx
    movzx edx, byte [esi+edx]
    mov dl, [ebp+edx]
    mov [edi], dl
    inc edi
    add eax, ebx
    cmp edi, [esp]
    jne .pixel
    add esp, 4
.done:
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

doom_fixed_multiply:
    mov eax, [esp+4]
    imul dword [esp+8]      ; signed 64-bit product in EDX:EAX
    shrd eax, edx, 16
    ret

doom_fixed_divide_in_range:
    mov eax, [esp+4]
    mov edx, eax
    sar edx, 16
    shl eax, 16             ; signed numerator times 65536 in EDX:EAX
    idiv dword [esp+8]
    ret
