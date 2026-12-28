cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bx, factor
    mov ax, 70
    stc
    mov [cs:factor], ax
    jnc fail
    cmp ax, 70
    jne fail
    mov dx, [cs:bx]
    cmp dx, ax
    jne fail
    cmp word [bx], 3
    jne fail
    cmp word [es:bx], 5
    jne fail
    push cs
    pop ds
    cmp byte [bx-1], '['
    jne fail
    cmp byte [bx+2], ']'
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'CS STORE AX OK',13,10,'$'
    times 0f8h-($-$$) db 0
    db '['
factor dw 7
    db ']'
    times 13 db 0
    dw 3
    times 14 db 0
    dw 5
