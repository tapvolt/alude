cpu 8086
bits 16
org 0x100

    mov bp, sp
    cmp bp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    cld

    mov es, [0x2c]          ; DS stays on the PSP and local buffers
    mov ax, es
    cmp ax, 0x01ff
    jne failed
    xor si, si
    call measure
    cmp cx, 2
    jne failed
    mov bx, empty_short
    call copy_list
    test di, di
    jnz failed
    cmp si, 0
    jne failed
    cmp cx, 2               ; retry the same measured request
    jne failed
    mov bx, empty_fit
    call copy_list
    cmp si, 2
    jne failed
    cmp di, empty_copy + 2
    jne failed
    cmp cx, 0
    jne failed

    xor si, si              ; verify the entire launch record is intact
    mov di, expected_live
    mov cx, 16
    call compare
    mov ax, ds
    mov es, ax
    mov si, incomplete
    call measure
    cmp cx, 0
    jne failed
    cmp di, incomplete + 16 ; the next byte would complete the pair
    jne failed
    jmp short local_list

failed:
    mov ax, 0x4c02
    int 0x21

local_list:
    mov si, sample
    call measure
    cmp cx, 9
    jne failed
    mov bx, sample_short
    call copy_list
    test di, di
    jnz failed
    cmp si, sample
    jne failed
    cmp cx, 9
    jne failed
    mov bx, sample_fit
    call copy_list
    cmp si, sample + 9
    jne failed
    cmp di, sample_copy + 9
    jne failed
    cmp cx, 0
    jne failed

    ; Check the source, remaining capacities, guards and every scratch byte.
    mov si, sample
    mov di, expected
    mov cx, buffers_end - sample
    call compare
    cmp sp, 0xfffe
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

compare:
    es lodsb
    cmp [di], al
    jne failed
    inc di
    loop compare
    ret

; ES:SI starts a 16-byte record. Return CX through the first double NUL,
; or zero on exhaustion. ES:0010 in the live record aliases PSP:0000.
measure:
    mov bx, si
    mov di, si
    mov cx, 16
.scan:
    jcxz .done
    xor al, al
    repne scasb
    jne .done
    jcxz .done
    mov si, di
    es lodsb
    dec cx
    mov di, si
    test al, al
    jnz .scan               ; first byte of another variable
    mov cx, di
    sub cx, bx
.done:
    mov si, bx
    ret

copy_list:
    jcxz bad_call
    call reserve
    cmp sp, 0xfffc
    jne bad_call
    test di, di
    jz .done                ; no reservation: leave ES:SI and CX for retry
.copy:
    es lodsb
    mov [di], al            ; DS:DI, not ES:DI
    inc di
    loop .copy
.done:
    ret

bad_call:
    jmp failed

; One-shot near allocator: DS:BX points to capacity, a guard, then storage.
; Reserve all CX bytes and return their DS offset in DI, or zero on refusal.
reserve:
    xor di, di
    cmp [bx], cx
    jb .done
    sub [bx], cx
    lea di, [bx+3]
.done:
    ret

incomplete    db 'Z=1234567890123', 0, 0
expected_live db 0, 0, 1, 0, 'C:\APP.COM', 0, 0

sample        db 'X=1', 0, 'Y=2', 0, 0, 1, 0, 'DEMO', 0
empty_short   dw 1
              db '[', 0xa5, 0xa5, 0xa5, ']'
empty_fit     dw 2
              db '<'
empty_copy    times 3 db 0xa5
              db '>'
sample_short  dw 8
              db '{'
              times 10 db 0xa5
              db '}'
sample_fit    dw 9
              db '('
sample_copy   times 10 db 0xa5
              db ')'
buffers_end:

expected      db 'X=1', 0, 'Y=2', 0, 0, 1, 0, 'DEMO', 0
              dw 1
              db '[', 0xa5, 0xa5, 0xa5, ']'
              dw 0
              db '<', 0, 0, 0xa5, '>'
              dw 8
              db '{'
              times 10 db 0xa5
              db '}'
              dw 0
              db '(X=1', 0, 'Y=2', 0, 0, 0xa5, ')'
message       db 'STARTUP ENV COPY OK', 13, 10, '$'
