cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, sample-12h
    mov bx, 3800h
    stc
    and word [ds:bp+2], 0c7ffh
    jc fail
    jo fail
    jns fail
    jnp fail
    or word [ds:bp+2], bx
    jc fail
    jo fail
    jns fail
    jnp fail
    cmp word [bp+2], 1234h
    jne fail
    cmp word [es:bp+2], 5678h
    jne fail
    mov si, bp
    cmp word [si+2], 0ba81h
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
msg db 'DS LOGIC OK',13,10,'$'
align 2
    db 0
    dw 1234h
    times 14 db 0
sample dw 0ba81h
    times 14 db 0
    dw 5678h
