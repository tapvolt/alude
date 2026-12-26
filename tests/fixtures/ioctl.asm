cpu 8086
bits 16
org 0x100

%macro query 1
    mov bx, %1
    mov dx, 0x5556
    mov ax, 0x4400
    stc
    int 0x21
    jc failed
    test dl, 0x80
    jz %%stream
    hlt
%%stream:
    cmp ax, 0x4400
    jne failed
    or dx, dx
    jne failed
%endmacro

    query 2
    mov ah, 0x45
    int 0x21
    jc failed
    cmp ax, 3
    jne failed
    query 3
    mov bx, 1
    mov cx, 3
    mov ah, 0x46
    int 0x21
    jc failed
    query 3
    mov ah, 0x3e
    int 0x21
    jc failed
    mov dx, 0x5556
    mov ax, 0x4400
    int 0x21
    jnc failed
    cmp ax, 6
    jne failed
    cmp dx, 0x5556
    jne failed
    mov ax, 0x4c00
    int 0x21
failed:
    mov ax, 0x4c01
    int 0x21
