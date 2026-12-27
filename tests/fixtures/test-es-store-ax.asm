cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov es, ax
    inc ax
    mov ds, ax
    mov bx, 85e2h
    mov bp, bx
    mov ax, 9148h
    stc
    mov [es:85e2h], ax
    jnc failed
    cmp ax, 9148h
    jne failed
    cmp word [es:bx], ax
    jne failed
    cmp byte [es:bx-1], '['
    jne failed
    cmp byte [es:bx+2], ']'
    jne failed
    cmp word [bx], 1234h
    jne failed
    cmp word [bp], 5678h
    jne failed
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'ES STORE AX OK',13,10,'$'
times 85e2h-100h-($-$$) db 0
    dw 5678h
    times 13 db 0
    db '[..]'
    times 13 db 0
    dw 1234h
