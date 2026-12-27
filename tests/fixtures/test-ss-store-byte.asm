cpu 8086
bits 16
org 0x100

    mov ds, [0x2c]          ; DS points one paragraph below SS
    mov di, field
    mov ax, 0x4258
    stc
    mov [ss:di], al
    jnc failed
    mov bp, field+3
    mov [ss:bp-2], ah
    cmp ax, 0x4258
    jne failed
    cmp word [bp-3], ax
    jne failed
    cmp word [di], 0x1234
    jne failed
    cmp di, field
    jne failed
    push cs
    pop ds
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
    dw 0x1234
    times 14 db 0
field dw 0x5678
message db 'SS BYTE OK', 13, 10, '$'
