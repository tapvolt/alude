cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    inc ax
    mov ss, ax
    mov sp, 0ff00h
    mov bx, 1
    mov dx, 3800h
    stc
    or dh, [cs:bx+49f4h]
    jc fail
    jo fail
    js fail
    jz fail
    jnp fail
    cmp dx, 7800h
    jne fail
    mov bp, 49f5h
    mov al, 0
    or al, [bp]
    jnz fail
    mov al, [es:bp]
    or al, al
    jnz fail
    or al, [bx+49f4h]
    jnz fail
    or al, [cs:bp]
    cmp al, 40h
    jne fail
    or bh, [cs:bx+49f4h]
    cmp bx, 4001h
    jne fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
msg db 'CS OR OK',13,10,'$'
times 49f5h-100h-($-$$) db 0
    db 40h
    times 48 db 0
