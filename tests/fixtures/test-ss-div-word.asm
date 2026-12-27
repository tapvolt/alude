cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bx, divisor
    mov ax, 1
    xor dx, dx
    stc
    div word [ss:bx]
    jnc failed
    cmp ax, 0
    jne failed
    cmp dx, 1
    jne failed
    mov bp, bx
    mov dx, 9
    mov ax, 0ffffh
    div word [ss:bp]
    cmp ax, 0ffffh
    jne failed
    cmp dx, 9
    jne failed
    cmp word [bp], 10
    jne failed
    cmp word [bx], 0
    jne failed
    cmp word [es:bx], 1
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
msg db 'SS DIV OK',13,10,'$'
align 2, db 0
    db 0
divisor dw 10
    times 14 db 0
    dw 0
    times 14 db 0
    dw 1
