cpu 8086
bits 16
org 100h

    mov bx, 0fffdh
    mov cx, 1
    clc
    sar bx, cl
    jnc failed
    jo failed
    jns failed
    cmp bx, 0fffeh
    jne failed
    mov cx, 8020h
    sar cx, cl
    jnc failed
    cmp cx, 0ffffh
    jne failed
    mov si, sp
    mov sp, 8000h
    mov cl, 16
    sar sp, cl
    mov dx, sp
    mov sp, si
    jnc failed
    cmp dx, 0ffffh
    jne failed
    mov cl, 0
    stc
    sar bx, cl
    jnc failed
    jnz failed
    mov dx, message
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
message db 'SAR CL OK',13,10,'$'
