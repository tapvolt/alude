cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, sample-68h
    mov dx, 4bb1h
    stc
    mov [ds:bp+68h], dx
    jnc failed
    cmp dx, 4bb1h
    jne failed
    cmp word [bp+68h], 1234h
    jne failed
    mov bx, sample
    cmp word [bx], dx
    jne failed
    cmp word [es:bx], 5678h
    jne failed
    cmp byte [bx-1], '['
    jne failed
    cmp byte [bx+2], ']'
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
align 2, db 0
    db '['
sample dw 1234h
    times 13 db 0
    db '[..]'
    times 13 db 0
    dw 5678h
msg db 'DS STORE OK',13,10,'$'
