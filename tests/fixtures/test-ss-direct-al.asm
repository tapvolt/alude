cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov ax, 5affh
    stc
    mov al, [ss:777ch]
    jnc fail
    cmp al, ' '
    jne fail
    cmp ax, 5a20h
    jne fail
    mov al, [777ch]
    cmp ax, 5a00h
    jne fail
    mov al, [es:777ch]
    cmp ax, 5a45h
    jne fail
    mov al, [ss:777dh]
    cmp ax, 5a81h
    jne fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'SS LOAD AL OK',13,10,'$'
times 777ch-100h-($-$$) db 0
    db ' ',81h
    times 14 db 0
    db 0
    times 15 db 0
    db 45h
