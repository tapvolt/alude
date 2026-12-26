cpu 8086
bits 16
org 0x100

    mov ax, 0x0010
    mov cx, 0x2204
    stc
    shr al, cl              ; D2 E8
    jc failed
    cmp ax, 1
    jne failed
    cmp cx, 0x2204
    jne failed

    mov ax, 0x815a
    mov cl, 1
    shr ah, cl              ; outgoing bit 0 and original sign are set
    jno failed
    jnc failed
    cmp ax, 0x405a
    jne failed
    shr cl, cl              ; 1 >> 1, preserve CH
    jnc failed
    jnz failed
    cmp cx, 0x2200
    jne failed
    mov cl, 32
    shr ch, cl              ; full count, never masked to five bits
    jnz failed
    jc failed
    cmp cx, 32
    jne failed

    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'SHR BYTE OK', 13, 10, '$'
