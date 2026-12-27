cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    stc
    mov ax, [ss:7778h]
    jnc failed
    cmp ax, 4bb1h
    jne failed
    mov ax, [ss:7779h]
    cmp ax, 0fe4bh
    jne failed
    mov ax, [7778h]
    cmp ax, 1357h
    jne failed
    mov ax, [es:7778h]
    cmp ax, 2468h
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
msg db 'SS LOAD AX OK',13,10,'$'
times 7778h-100h-($-$$) db 0
    db 0b1h,4bh,0feh
    times 13 db 0
    dw 1357h
    times 14 db 0
    dw 2468h
