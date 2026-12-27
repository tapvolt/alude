cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, sample-14h
    mov bx, 3fffh
    stc
    and word [ds:bp+4], bx
    jc fail
    jo fail
    js fail
    jnp fail
    jz fail
    cmp bx, 3fffh
    jne fail
    cmp word [bp+4], 1234h
    jne fail
    cmp word [es:bp+4], 5678h
    jne fail
    mov si, bp
    cmp word [si+4], 3fffh
    jne fail
    mov bx, 0c000h
    and word [ds:bp+4], bx
    jnz fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'DS AND OK',13,10,'$'
align 2
    db 0
    dw 1234h
    times 14 db 0
sample dw 0ffffh
    times 14 db 0
    dw 5678h
