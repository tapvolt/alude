cpu 8086
bits 16
org 100h

    mov ax, 0
    mov dx, 10
    stc
    imul dx
    jc fail
    jo fail
    or ax, dx
    jnz fail
    mov ax, 8000h
    mov dx, -1
    imul dx
    jnc fail
    jno fail
    cmp ax, 8000h
    jne fail
    or dx, dx
    jnz fail
    mov ax, 8000h
    imul ax
    jnc fail
    jno fail
    cmp dx, 4000h
    jne fail
    or ax, ax
    jnz fail
    mov ax, 7
    imul word [factor]
    jc fail
    jo fail
    cmp ax, -21
    jne fail
    cmp dx, -1
    jne fail
    mov bp, factor
    mov ax, 8000h
    imul word [bp+2]
    jc fail
    jo fail
    cmp ax, 8000h
    jne fail
    cmp dx, -1
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'IMUL OK',13,10,'$'
align 2
    db 0
factor dw -3,1
