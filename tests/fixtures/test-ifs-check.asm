cpu 8086
bits 16
org 100h

    mov ax, 352fh
    int 21h
    push es
    push bx
    mov bx, 0ffffh
    mov es, bx
    mov di, bx
    mov cx, 1234h
    mov dx, 0abcdh
    mov ax, 0500h
    stc
    std
    pushf
    pop si
    int 2fh
    pushf
    pop bp
    cld
    cmp si, bp
    jne fail
    cmp ax, 0500h
    jne fail
    cmp al, 0ffh
    je fail
    cmp bx, 0ffffh
    jne fail
    cmp cx, 1234h
    jne fail
    cmp dx, 0abcdh
    jne fail
    mov ax, es
    cmp ax, di
    jne fail
    cmp di, 0ffffh
    jne fail

    mov dx, installed
    mov ax, 252fh
    int 21h
    mov ax, 0500h
    int 2fh
    cmp ax, 05ffh
    jne fail
    pop dx
    pop ds
    mov ax, 252fh
    int 21h
    push cs
    pop ds
    clc
    mov ax, 0500h
    int 2fh
    jc fail
    or al, al
    jnz fail
    mov dx, msg
    mov ah, 9
    int 21h
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
installed:
    mov al, 0ffh
    iret
msg db 'IFSFUNC ABSENT',13,10,'$'
