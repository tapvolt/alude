cpu 8086
bits 16
org 0x100

    xor cx, cx              ; ZF and PF set, CL zero
    mov bx, 0x5a80
    rol bl, 1
    jnc failed
    jno failed
    jnz failed
    cmp bx, 0x5a01
    jne failed
    mov bx, 0xc031
    stc
    rol bh, 1
    jnc failed
    jo failed
    cmp bx, 0x8131
    jne failed
    mov cl, 0x40
    stc
    rol cl, 1
    jc failed
    jno failed
    cmp cx, 0x0080
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'ROL BYTE OK', 13, 10, '$'
