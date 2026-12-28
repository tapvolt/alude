cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov ax, 45c8h
    stc
    sub ax, [ss:7b84h]
    jnz failed
    jc failed
    cmp ax, 0
    jne failed
    mov bp, sample
    mov dx, 8000h
    sub dx, [ss:bp]
    jno failed
    cmp dx, 7fffh
    jne failed
    cmp word [ss:bp], 1
    jne failed
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS SUB OK',13,10,'$'
align 2, db 0
    db 0
sample dw 1
    times 7b84h-100h-($-$$) db 0
    dw 45c8h
