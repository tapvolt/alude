cpu 8086
bits 16
org 100h

    mov dx, pattern
    mov cx, 37h
    mov ax, 4effh
    clc
    int 21h
    jnc failed
    cmp ax, 12h
    jne failed
    cmp cx, 37h
    jne failed
    cmp dx, pattern
    jne failed
    cmp word [pattern], 2e2ah
    jne failed

    mov si, ds
    mov dx, 0ffffh
    mov ds, dx
    mov ah, 1ah
    int 21h
    mov ax, 4f00h
    clc
    int 21h
    jnc failed
    cmp ax, 12h
    jne failed
    mov ah, 2fh
    int 21h
    cmp bx, 0ffffh
    jne failed
    mov ax, es
    cmp ax, 0ffffh
    jne failed
    mov ds, si
    mov dx, message
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
pattern db '*.*',0
message db 'SEARCH OK',13,10,'$'
