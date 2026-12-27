cpu 8086
bits 16
org 100h

    mov di, 0
    mov cx, 0
    mov ax, 7fffh
    inc ax
    clc
    rol di, 1
    jo fail
    jc fail
    jz fail
    jns fail
    ror di, 1
    jo fail
    jc fail
    cmp di, 0
    jne fail
    mov cx, 8000h
    rol cx, 1
    jnc fail
    jno fail
    jnz fail
    cmp cx, 1
    jne fail
    clc
    ror cx, 1
    jnc fail
    jno fail
    cmp cx, 8000h
    jne fail
    mov bx, sp
    mov sp, 8001h
    ror sp, 1
    mov dx, sp
    mov sp, bx
    jnc fail
    jo fail
    cmp dx, 0c000h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'ROTATE WORD OK',13,10,'$'
