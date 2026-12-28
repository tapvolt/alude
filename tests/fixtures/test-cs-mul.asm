cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    mov ax, 10
    stc
    mul word [cs:factor]
    jc fail
    jo fail
    cmp ax, 70
    jne fail
    cmp dx, 0
    jne fail
    mov bp, factor+2
    mov ax, 0ffffh
    clc
    mul word [cs:bp-2]
    jnc fail
    jno fail
    cmp ax, 0fff9h
    jne fail
    cmp dx, 6
    jne fail
    mov bx, [cs:factor]
    cmp bx, 7
    jne fail
    cmp word [factor], 3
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
msg db 'CS MUL OK',13,10,'$'
    times 0f9h-($-$$) db 0
factor dw 7
    times 14 db 0
    dw 3
