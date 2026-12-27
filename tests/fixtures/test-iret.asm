cpu 8086
bits 16
org 100h

    mov bx, sp
    stc
    std
    pushf
    push cs
    mov ax, resumed
    push ax
    clc
    cld
    iret
    jmp failed
resumed:
    jnc failed
    pushf
    pop ax
    cld
    test ax, 400h
    jz failed
    cmp sp, bx
    jne failed
    mov dx, message
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
message db 'IRET OK',13,10,'$'
