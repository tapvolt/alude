cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bx, 0061h
    mov ax, 0ab61h
    stc
    mov al, [ss:bx+7275h]
    jnc fail
    cmp ax, 0ab98h
    jne fail
    test al, 0c0h
    jz fail
    mov al, [bx+7275h]
    cmp ax, 0ab00h
    jne fail
    mov al, [es:bx+7275h]
    cmp ax, 0ab45h
    jne fail
    mov bp, 72d5h
    mov ah, [ss:bp+1]
    cmp ax, 9845h
    jne fail
    mov bh, [ss:bx+7275h]
    cmp bx, 9861h
    jne fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'SS BYTE LOAD OK',13,10,'$'
times 72d6h-100h-($-$$) db 0
    db 98h
    times 15 db 0
    db 0
    times 15 db 0
    db 45h
