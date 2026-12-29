cpu 8086
bits 16
%ifdef MZ
org 0
    db 'MZ'
    dw end_image, 1, 0, 2
    dw 16, 16, (end_image-$$-32+15)/16, 100h
    dw 0, 0, 0, 28, 0
    times 32-($-$$) db 0
%else
org 100h
%endif
    mov ah, 4fh
    int 21h
    mov bx, 0a55ah
    mov cx, 1234h
    mov dx, 5678h
    mov di, 0ffffh
    mov es, di
    mov ds, di
    mov si, di
    stc
    mov ax, 6300h
    int 21h
    jc fail
    cmp ax, 6300h
    jne fail
    cmp si, 0eh
    jne fail
    mov ax, ds
    cmp ax, 01feh
    jne fail
    cmp word [si], 0
    jne fail
    cmp byte [si+1], 0
    jne fail
    cmp bx, 0a55ah
    jne fail
    cmp cx, 1234h
    jne fail
    cmp dx, 5678h
    jne fail
    mov ax, es
    cmp ax, di
    jne fail
    mov ax, 01fdh
    mov ds, ax
    cmp word [1eh], 0
    jne fail
    mov ax, 6300h
    clc
    int 21h
    jc fail
    cmp word [si], 0
    jne fail
    xor bx, bx
    mov ah, 59h
    int 21h
    cmp ax, 18
    jne fail
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
end_image:
