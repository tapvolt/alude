cpu 8086
bits 16
org 100h

    mov bx, 7e40h
    mov cx, 5500h
    clc
    shl bl, 1
    jz fail
    jnc clear
fail:
    mov ax, 4c01h
    int 21h
clear:
    jno fail
    jns fail
    jp fail
    cmp bx, 7e80h
    jne fail
    mov cl, 80h
    shl cl, 1
    jnz fail
    jnc fail
    jno fail
    cmp cx, 5500h
    jne fail
    mov ax, 0c153h
    shl ah, 1
    jnc fail
    jo fail
    cmp ax, 8253h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
msg db 'SHL ONE OK',13,10,'$'
