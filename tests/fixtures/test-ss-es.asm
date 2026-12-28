cpu 8086
bits 16
org 100h

    mov dx, ss
    mov ax, dx
    inc ax
    mov es, ax
    inc ax
    mov ss, ax
    mov bx, slot
    stc
    mov es, [ss:bx]
    jnc failed
    mov cx, es
    cmp cx, 3456h
    jne failed
    mov bp, bx
    mov es, [ss:bp+2]
    mov cx, es
    cmp cx, 5678h
    jne failed
    mov ss, dx
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS ES OK',13,10,'$'
align 2, db 0
    db 0
slot dw 1111h,2222h
    times 12 db 0
    dw 3333h,4444h
    times 12 db 0
    dw 3456h,5678h
