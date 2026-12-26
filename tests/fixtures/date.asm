cpu 8086
bits 16
org 0x100

    mov ax, 0xf000
    mov es, ax
    mov bx, 0xfff5
    mov cx, 8
scan:
    cmp byte [es:bx], '0'
    jb unavailable
    jmp failed
unavailable:
    mov al, [es:bx]
    or al, al
    jne failed
    inc bx
    loop scan
    mov ax, 0x4c00
    int 0x21
failed:
    mov ax, 0x4c01
    int 0x21
