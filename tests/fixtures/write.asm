cpu 8086
bits 16
org 0x100

    mov bx, 1           ; stdout
    xor cx, cx
    mov cl, [0x80]
    jcxz .payload
    dec cx              ; skip only the first separator
.payload:
    mov dx, 0x82
    call write
    mov dx, newline
    mov cx, 2
    call write
    ret

write:
    mov ah, 0x40
    int 0x21
    jc .failed
    cmp ax, cx
    jne .failed
    ret
.failed:
    mov ax, 0x4c01
    int 0x21

newline: db 13, 10
