cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    stc
    dec word [ss:7b8ch]
    jnc fail
    jns fail
    jo fail
    jnp fail
    cmp word [ss:7b8ch], 8421h
    jne fail
    mov bx, 7b8ch
    cmp word [bx], 1234h
    jne fail
    cmp word [es:bx], 5678h
    jne fail
    mov bp, 7b8fh
    clc
    dec word [ss:bp]
    jc fail
    jns fail
    cmp word [bp], byte -1
    jne fail
    stc
    dec word [ss:bx+5]
    jnc fail
    jno fail
    js fail
    cmp word [ss:bx+5], 7fffh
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
msg db 'SS DEC OK',13,10,'$'
times 7b8ch-100h-($-$$) db 0
    dw 8422h
    db 0
    dw 0, 8000h
    times 9 db 0
    dw 1234h
    times 14 db 0
    dw 5678h
