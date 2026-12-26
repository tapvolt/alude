cpu 8086
bits 16
org 0x100

    mov bx, 0xffff
    mov si, 0x08a0
    mov cx, 0x1234
    mov dx, 0x5678
    xor ax, ax
    mov ds, ax
    mov ax, 0x6300
    int 0x21
    jnc failed
    jne failed
    cmp ax, 0x63ff
    jne failed
    mov ax, ds
    or ax, ax
    jne failed
    cmp si, 0x08a0
    jne failed

    mov ds, bx
    mov si, bx
    mov di, 0x4444
    cmp cx, bx               ; CF set, ZF clear
    mov ax, 0x6300
    int 0x21
    mov di, ds
    jnc pointer
    xor di, di
pointer:
    test di, di
    jne failed
    cmp ax, 0x63ff
    jne failed
    mov ax, ds
    cmp ax, bx
    jne failed
    cmp si, 0xffff
    jne failed
    cmp cx, 0x1234
    jne failed
    cmp dx, 0x5678
    jne failed
    mov ax, 0x4c00
    int 0x21
failed:
    mov ax, 0x4c01
    int 0x21
