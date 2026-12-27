cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    stc
    mov word [ss:7476h], 1
    jnc failed
    mov bx, 7476h
    push word [ss:bx]
    pop ax
    cmp ax, 1
    jne failed
    cmp word [bx], 1234h
    jne failed
    cmp word [es:bx], 5678h
    jne failed
    mov bp, 7475h
    mov word [ss:bp], 0abcdh
    cmp word [bp], 0abcdh
    jne failed
    mov word [ss:bx], 0fedch
    cmp word [bp], 0dccdh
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
msg db 'SS STORE IMM OK',13,10,'$'
times 7476h-100h-($-$$) db 0
    dw 2
    times 14 db 0
    dw 1234h
    times 14 db 0
    dw 5678h
