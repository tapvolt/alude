cpu 8086
bits 16
org 0x100

    mov ax, 0x0030
    mov cx, 0x22c0
    stc
    shr cl, 1
    shr cl, 1
    cmp cl, al
    je equal
failed:
    mov ax, 0x4c01
    int 0x21
equal:
    cmp cx, 0x2230
    jne failed
    cmp ax, 0x0030
    jne failed
    mov ax, 0x815a
    shr ah, 1
    jno failed
    jnc failed
    cmp ax, 0x405a
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
message db 'SHR ONE OK', 13, 10, '$'
