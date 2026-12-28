cpu 8086
bits 16
org 100h

    mov di, field
    mov ax, 5a31h
    stc
    xchg al, [di]
    jnc failed
    cmp ax, 5a41h
    jne failed
    cmp word [di], 4231h
    jne failed
    mov bx, di
    clc
    xchg ah, [bx+1]
    jc failed
    cmp ax, 4241h
    jne failed
    cmp word [di], 5a31h
    jne failed
    mov dx, message
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
message db 'XCHG BYTE OK',13,10,'$'
align 2, db 0
    db 0
field db 'AB'
