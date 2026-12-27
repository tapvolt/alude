cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    stc
    cmp word [ss:7b90h], strict word 854ah
    jbe equal
failed:
    mov ax, 4c01h
    int 21h
    times 16-($-failed) db 90h
equal:
    jne failed
    jc failed
    mov bp, 7b93h
    cmp word [ss:bp], strict word 0080h
    jbe failed
    cmp word [ss:bp], strict word 0ff81h
    jnc failed
    cmp word [ss:bp], byte -128
    jne failed
    mov bx, 7b90h
    cmp word [bx], 1234h
    jne failed
    cmp word [es:bx], 5678h
    jne failed
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
msg db 'SS CMP IW OK',13,10,'$'
times 7b90h-100h-($-$$) db 0
    dw 854ah
    db 0
    dw 0ff80h
    times 11 db 0
    dw 1234h
    times 14 db 0
    dw 5678h
