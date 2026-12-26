cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES points one paragraph below DS
    mov bx, table
    xor ax, ax
    mov ah, 0x5a
    std
    stc
    xlat                    ; table[0], preserve CF, ZF and AH
    jnc failed
    jnz failed
    cld
    cmp ax, 0x5a80
    jne failed
    xlat                    ; unsigned index 80h
    cmp ax, 0x5aff
    jne failed
    xlat                    ; unsigned index FFh
    cmp ax, 0x5a41
    jne failed
    cmp bx, table
    jne failed
    mov bx, 0xffff
    mov al, 1
    xlat                    ; DS:0000 contains INT 20h
    cmp ax, 0x5acd
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    cld
    mov ax, 0x4c01
    int 0x21

message db 'XLAT OK', 13, 10, '$'
    times 16 db 0
table db 0x80
    times 127 db 0
    db 0xff
    times 126 db 0
    db 0x41
