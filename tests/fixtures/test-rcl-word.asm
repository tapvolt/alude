cpu 8086
bits 16
org 100h

    mov ax, 8000h
    mov cx, 0
    stc
    rcl ax, 1
    jnc fail
    jno fail
    cmp ax, 1
    jne fail
    mov bx, sp
    mov sp, 4000h
    clc
    rcl sp, 1
    mov dx, sp
    mov sp, bx
    jc fail
    jno fail
    cmp dx, 8000h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'RCL WORD OK',13,10,'$'
