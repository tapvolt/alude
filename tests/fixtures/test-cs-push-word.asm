cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov ss, ax
    mov sp, 8001h
    mov bx, 52h
    stc
    jmp probe
times 4b1ch-100h-($-$$) db 0
probe:
    push word [cs:bx+4d9bh]
    pop dx
    jnc failed
    cmp dx, 51e3h
    jne failed
    mov bp, sample
    push word [cs:bp]
    pop ax
    cmp ax, dx
    jne failed
    cmp sp, 8001h
    jne failed
    cmp word [bp], 4321h
    jne failed
    mov bx, sample
    cmp word [bx], 1234h
    jne failed
    mov ax, cs
    mov ss, ax
    mov sp, 0fffeh
    mov ds, ax
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'CS PUSH OK',13,10,'$'
times 4dedh-100h-($-$$) db 0
sample dw 51e3h
    times 14 db 0
    dw 1234h
    times 14 db 0
    dw 4321h
