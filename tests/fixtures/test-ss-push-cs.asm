cpu 8086
bits 16
org 100h

    mov bx, cs
    mov ax, bx
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov si, sp
    mov sp, 90efh
    stc
    ss push cs
    pop dx
    jnc failed
    cmp dx, bx
    jne failed
    cmp sp, 90efh
    jne failed
    push cs
    pop ds
    mov sp, si
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS PUSH CS OK',13,10,'$'
