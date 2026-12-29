cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    mov di, record
    mov cx, 5a00h
    stc
    mov cl, [cs:di+3]
    jnc fail
    cmp cx, 5a76h
    jne fail
    mov bx, record
    mov bh, [cs:bx+3]
    cmp bh, 76h
    jne fail
    cmp byte [di+3], 0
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
msg db 'CS LOAD OK',13,10,'$'
record db 'abcv'
times 16 db 0
