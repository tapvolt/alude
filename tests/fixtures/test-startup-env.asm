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
    xor di, di
    mov bx, path
    mov dx, path_end
    call copy_name
    cmp si, 15              ; consumed the terminator, not the pad
    jne failed
    cmp cx, 1
    jne failed

    mov ax, ds
    mov es, ax              ; back to the entry segment
    mov di, sample
    mov bx, other
    mov dx, other_end
    call copy_name
    cmp si, sample + 16     ; this terminator is the last byte
    jne failed
    cmp cx, 0
    jne failed

    ; Compare both copies, including their NULs and all four guards.
    mov si, expected
    mov di, buffers
    mov cx, buffers_end - buffers
.verify:
    lodsb
    cmp [di], al
    jne failed
    inc di
    loop .verify
    cmp sp, bp
    jne failed
    cmp word [bp], 0
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through PSP:0000

failed:
    mov ax, 0x4c02
    int 0x21

; ES:DI starts a 16-byte record. DS:[BX,DX) must fit the name exactly.
copy_name:
    mov cx, 16              ; environment offset 0010h aliases PSP:0000
.scan:
    jcxz failed
    xor al, al
    repne scasb
    jne failed
    jcxz failed
    mov si, di
    es lodsb
    dec cx
    mov di, si              ; a nonzero lookahead starts the next variable
    test al, al
    jnz .scan

    cmp cx, 2               ; SI now points at the little-endian count
    jb failed
    es lodsb
    cmp al, 1
    jne failed
    es lodsb
    test al, al
    jnz failed
    sub cx, 2

    mov di, bx
.copy:
    jcxz failed
    cmp di, dx
    jae failed
    es lodsb
    dec cx
    mov [di], al
    inc di
    test al, al
    jnz .copy
    cmp di, dx
    jne failed
    ret

sample   db 'X=1', 0, 'Y=2', 0, 0, 1, 0, 'DEMO', 0
expected db '[C:\APP.COM', 0, ']<DEMO', 0, '>'
buffers:
         db '['
path     times 11 db 0xa5
path_end db ']', '<'
other    times 5 db 0xa5
other_end db '>'
buffers_end:
message  db 'STARTUP ENV OK', 13, 10, '$'
