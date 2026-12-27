cpu 8086
bits 16
org 0x100

    mov ds, [0x2c]          ; DS is one paragraph below CS
    mov bx, cs
    inc bx
    mov es, bx
    mov si, source
    mov ax, 0x5a00
    cld
    stc
    cs lodsb
    jnc failed
    cmp ax, 0x5a43
    jne failed
    lodsb
    cmp ax, 0x5a64
    jne failed
    es lodsb
    cmp ax, 0x5a65
    jne failed
    cmp si, source+3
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

    db 'Ddx'
    times 13 db 0
source db 'Ccx'
    times 13 db 0
    db 'Eee'
message db 'CS LODSB OK', 13, 10, '$'
