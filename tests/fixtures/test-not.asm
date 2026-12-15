cpu 8086
bits 16
org 0x100

    mov ax, 0x8000
    add ax, ax          ; CF, OF and ZF set, SF clear
    mov ax, 0x1234
    not ax
    jnc failed
    jno failed
    jnz failed
    js failed
    cmp ax, 0xedcb
    jne failed

    not ax              ; equality above cleared CF
    jc failed
    cmp ax, 0x1234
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

message: db 'NOT OK', 13, 10
message_end:
