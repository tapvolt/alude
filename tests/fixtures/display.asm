cpu 8086
bits 16
org 0x100

    mov ax, 0x40
    mov es, ax
    mov ax, 0x5aff
    db 0x26, 0xa0, 0x4a, 0x00  ; MOV AL,ES:[004Ah]
    cmp ax, 0x5a00
    jne failed
    mov bx, 0x4c
    mov ax, [es:bx]
    or ax, ax
    jne failed
    mov ax, 0x4c00
    int 0x21
failed:
    mov ax, 0x4c01
    int 0x21
