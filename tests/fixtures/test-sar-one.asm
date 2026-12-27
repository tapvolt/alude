cpu 8086
bits 16
org 100h

    mov di, 8800h
    xor cx, cx
    sar di, 1
    jc fail
    jo fail
    jns fail
    jz fail
    jnp fail
    cmp di, 0c400h
    jne fail
    mov cx, 8001h
    sar cx, 1
    jnc fail
    jo fail
    cmp cx, 0c000h
    jne fail
    mov bx, sp
    mov sp, 0ffffh
    sar sp, 1
    mov ax, sp
    mov sp, bx
    jnc fail
    cmp ax, 0ffffh
    jne fail
    mov dx, 1
    sar dx, 1
    jnz fail
    jnc fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'SAR ONE OK',13,10,'$'
