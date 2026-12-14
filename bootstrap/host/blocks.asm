; @file blocks.asm
; @brief Copy, clear and hash buffers for the host bootstrap programs.
;
; CupidBuild's 32-bit host helpers call these routines with i386 cdecl
; stack arguments. Preserve EBX, ESI, EDI and EBP and return with DF clear.
; The memory functions return the destination in EAX. SHA-256 updates
; eight caller-owned state words for one 64-byte block (486+ BSWAP).

[BITS 32]
section .text
global memcpy:function
global memset:function
global cupid_bootstrap_sha_block:function

memcpy:
    push esi
    push edi
    mov edi, [esp + 12]
    mov esi, [esp + 16]
    mov ecx, [esp + 20]
    mov eax, edi
    cld
    rep movsb
    pop edi
    pop esi
    ret

memset:
    push edi
    mov edi, [esp + 8]
    mov eax, [esp + 12]
    mov ecx, [esp + 16]
    cld
    rep stosb
    mov eax, [esp + 8]
    pop edi
    ret

; void cupid_bootstrap_sha_block(state, block, round_constants)
; Keep padding, streaming and the round constants in the common C code.
; ESP holds 72 state words followed by 64 schedule words. Moving the
; state window down one word each round avoids copying six registers.
cupid_bootstrap_sha_block:
    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    sub esp, 544
    mov esi, [ebp + 8]
    lea edi, [esp + 256]
    mov ecx, 8
    cld
    rep movsd
    mov esi, [ebp + 12]
    mov ecx, 16
.load:
    mov eax, [esi]
    bswap eax
    mov [edi], eax
    add esi, 4
    add edi, 4
    dec ecx
    jnz .load

    ; W[t] = sigma0(W[t-15]) + sigma1(W[t-2]) + W[t-16] + W[t-7]
    mov ecx, 48
.expand:
    mov eax, [edi - 60]
    mov edx, eax
    mov ebx, eax
    ror eax, 7
    ror edx, 18
    shr ebx, 3
    xor eax, edx
    xor eax, ebx
    mov edx, [edi - 8]
    mov ebx, edx
    mov esi, edx
    ror edx, 17
    ror ebx, 19
    shr esi, 10
    xor edx, ebx
    xor edx, esi
    add eax, edx
    add eax, [edi - 64]
    add eax, [edi - 28]
    mov [edi], eax
    add edi, 4
    dec ecx
    jnz .expand

    lea esi, [esp + 256]
    mov edi, [ebp + 16]
    xor ecx, ecx
.round:
    ; T1 = Sigma1(e) + Ch(e,f,g) + h + K[t] + W[t]
    mov eax, [esi + 16]
    mov edx, eax
    mov ebx, eax
    ror eax, 6
    ror edx, 11
    ror ebx, 25
    xor eax, edx
    xor eax, ebx
    mov edx, [esi + 20]
    xor edx, [esi + 24]
    and edx, [esi + 16]
    xor edx, [esi + 24]
    add eax, edx
    add eax, [esi + 28]
    add eax, [edi + ecx]
    add eax, [esp + ecx + 288]
    add [esi + 12], eax

    ; New a = T1 + Sigma0(a) + Maj(a,b,c)
    mov edx, [esi]
    mov ebx, edx
    ror edx, 2
    ror ebx, 13
    xor edx, ebx
    mov ebx, [esi]
    ror ebx, 22
    xor edx, ebx
    add eax, edx
    mov edx, [esi]
    mov ebx, edx
    xor edx, [esi + 4]
    and ebx, [esi + 4]
    and edx, [esi + 8]
    xor edx, ebx
    add eax, edx
    sub esi, 4
    mov [esi], eax
    add ecx, 4
    cmp ecx, 256
    jne .round

    mov edi, [ebp + 8]
    mov ecx, 8
.accumulate:
    mov eax, [esi]
    add [edi], eax
    add esi, 4
    add edi, 4
    dec ecx
    jnz .accumulate
    add esp, 544
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret
