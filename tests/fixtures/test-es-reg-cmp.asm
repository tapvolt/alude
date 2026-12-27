cpu 8086
bits 16
org 100h

    mov ax, 0ffffh
    mov es, ax
    mov ax, 2000h
    mov dx, 2002h
    stc
    es cmp dx, ax
    jae higher
    jmp failed
higher:
    je failed
    es cmp ax, dx
    jnc failed
    es cmp dx, dx
    jne failed
    cmp ax, 2000h
    jne failed
    cmp dx, 2002h
    jne failed
    mov dx, text
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
text db 'ES REG CMP OK',13,10,'$'
