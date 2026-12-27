cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bx, 0045h
    stc
    test byte [ss:bx+7275h], 0e0h
    jne nonzero
fail:
    mov ax, 4c01h
    int 21h
    times 10-($-fail) db 90h
nonzero:
    jc fail
    jo fail
    js fail
    jp fail
    cmp byte [bx+7275h], 0
    jne fail
    cmp byte [es:bx+7275h], 80h
    jne fail
    test byte [ss:bx+7275h], 0
    jnz fail
    jnp fail
    mov bp, 72b9h
    test byte [ss:bp+1], 18h
    jnp fail
    push cs
    pop ds
    cmp byte [bx+7275h], 58h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
msg db 'SS TEST OK',13,10,'$'
times 72bah-100h-($-$$) db 0
    db 58h
    times 15 db 0
    db 0
    times 15 db 0
    db 80h
