cpu 8086
bits 16
org 0x100

    mov bp, sp
    mov bx, 0x1234
    mov cx, 0x5678
    xor ax, ax              ; ZF set
    mov ah, 0x30
    stc
    cli
    int 0x21                ; software INT still returns the DOS version
    jnc failed
    jnz failed
    sti
    jnc failed
    jnz failed
    cmp ax, 0x1e03
    jne failed
    test bx, bx
    jnz failed
    test cx, cx
    jnz failed
    cmp sp, bp
    jne failed
    cmp word [bp], 0        ; entry return word through SS
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db 'CLI STI OK', 13, 10, '$'
