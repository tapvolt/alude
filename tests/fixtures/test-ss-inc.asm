cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    clc
    inc word [ss:7a12h]
    jc fail
    jz fail
    js fail
    jo fail
    jp fail
    mov bx, 7a12h
    cmp word [ss:bx], 1
    jne fail
    cmp word [bx], 1111h
    jne fail
    cmp word [es:bx], 2222h
    jne fail
    mov bp, 7a15h
    stc
    inc word [ss:bp]
    jnc fail
    jno fail
    jns fail
    cmp word [bp], 8000h
    jne fail
    stc
    inc word [ss:bx+5]
    jnz fail
    jnc fail
    jnp fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'SS INC OK',13,10,'$'
times 7a12h-100h-($-$$) db 0
    dw 0
    db 0
    dw 7fffh, 0ffffh
    times 9 db 0
    dw 1111h
    times 14 db 0
    dw 2222h
