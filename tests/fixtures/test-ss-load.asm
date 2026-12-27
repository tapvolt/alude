cpu 8086
bits 16
org 0x100

    mov ds, [0x2c]          ; DS one paragraph below SS
    mov di, field
    stc
    mov di, [ss:di]
    jnc failed
    cmp di, 0x4567
    jne failed
    mov bp, field+2
    mov bp, [ss:bp-2]
    cmp bp, di
    jne failed
    mov bx, field
    mov ax, [bx]
    cmp ax, 0x1234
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
field dw 0x4567
message db 'SS LOAD OK', 13, 10, '$'
