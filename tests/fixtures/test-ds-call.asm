cpu 8086
bits 16
org 0x100

    mov ax, cs
    inc ax
    mov ds, ax
    mov bx, sp
    stc
    ds call near inspect
resume:
    jnc failed
    cmp sp, bx
    jne failed
    cmp ax, resume
    jne failed
    push cs
    pop ds
    mov dx, message
    mov ah, 9
    int 0x21
    ret
inspect:
    mov bp, sp
    mov ax, [bp]
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'DS CALL OK',13,10,'$'
