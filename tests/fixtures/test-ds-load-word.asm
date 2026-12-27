cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, 7df6h
    mov dx, 3fffh
    stc
    mov dx, [ds:bp+2]
    jnc fail
    cmp dx, 3800h
    jne fail
    mov dx, [bp+2]
    cmp dx, 1234h
    jne fail
    mov dx, [es:bp+2]
    cmp dx, 5678h
    jne fail
    inc bp
    mov bp, [ds:bp+2]
    cmp bp, 0ab38h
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
msg db 'DS LOAD OK',13,10,'$'
times 7df8h-100h-($-$$) db 0
    dw 1234h
    times 14 db 0
    dw 3800h
    db 0abh
    times 13 db 0
    dw 5678h
