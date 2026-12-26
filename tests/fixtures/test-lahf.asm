cpu 8086
bits 16
org 0x100

    mov ax, 0xff0b
    cmp al, 1              ; 0Ah has even parity
    lahf
    jc failed
    jz failed
    cmp ax, 0x060b
    jne failed

    xor ax, ax
    stc
    lahf
    jnc failed
    jnz failed
    cmp ax, 0x4700
    jne failed

    mov ax, 0x007f
    add al, 1              ; OF, SF and AF set, PF clear
    lahf
    jno failed
    jns failed
    jc failed
    cmp ax, 0x9280
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'LAHF OK', 13, 10, '$'
