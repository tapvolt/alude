cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov si, sp
    mov sp, 90e2h
    stc
    push word [ss:83d2h]
    pop dx
    jnc failed
    cmp dx, 2ea3h
    jne failed
    mov bp, 83d1h
    push word [ss:bp]
    pop ax
    cmp ax, 0a355h
    jne failed
    mov bx, 83d2h
    cmp word [bx], 1234h
    jne failed
    cmp word [es:bx], 5678h
    jne failed
    cmp sp, 90e2h
    jne failed
    mov sp, si
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS PUSH WORD OK',13,10,'$'
times 83d1h-100h-($-$$) db 0
    db 55h
    dw 2ea3h
    times 14 db 0
    dw 1234h
    times 14 db 0
    dw 5678h
