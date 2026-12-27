cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    stc
    cmp word [ss:7478h], byte 0
    jne failed
    jc failed
    mov bp, 747bh
    cmp word [ss:bp], byte -128
    jne failed
    cmp word [ss:bp], byte -1
    jnc failed
    cmp word [ss:bp], byte 127
    jbe failed
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS CMP OK',13,10,'$'
times 7478h-100h-($-$$) db 0
    db 0,0,0,80h,0ffh
    times 11 db 0
    dw 1234h
    times 14 db 0
    dw 5678h
