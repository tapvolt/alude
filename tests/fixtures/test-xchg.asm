cpu 8086
bits 16
org 0x100

    mov si, 0x0100
    mov di, 0x17df
    xchg si, di
    cmp si, 0x17df
    jne failed
    cmp di, 0x0100
    jne failed

    mov ax, 0x12ab
    mov bx, 0x34cd
    xchg ax, bx
    cmp ax, 0x34cd
    jne failed
    cmp bx, 0x12ab
    jne failed
    xchg bl, bh
    cmp bx, 0xab12
    jne failed

    mov bx, 1
    mov dx, message
    mov cx, message_end - message
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message: db 'XCHG OK', 13, 10
message_end:
