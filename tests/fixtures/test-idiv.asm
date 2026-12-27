cpu 8086
bits 16
org 100h

    mov ax, 42
    xor dx, dx
    mov bx, 2
    stc
    idiv bx
    jnc fail
    cmp ax, 21
    jne fail
    or dx, dx
    jnz fail
    mov ax, -17
    cwd
    mov bx, -5
    idiv bx
    cmp ax, 3
    jne fail
    cmp dx, -2
    jne fail
    mov ax, 17
    cwd
    idiv word [divisor]
    cmp ax, -3
    jne fail
    cmp dx, 2
    jne fail
    mov bp, divisor
    mov ax, -17
    cwd
    idiv word [bp+2]
    cmp ax, -3
    jne fail
    cmp dx, -2
    jne fail
    mov ax, 8000h
    cwd
    mov bx, 1
    idiv bx
    cmp ax, 8000h
    jne fail
    or dx, dx
    jnz fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'IDIV OK',13,10,'$'
align 2
    db 0
divisor dw -5, 5
