cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; environment is one paragraph below DS and SS
    mov bx, decoy - 14
    xor cx, cx
    stc
    shl word [es:bx+14], 1  ; 26 D1 67 0E
    jc failed
    jz failed
    cmp word [sample], 2
    jne failed

    mov cx, 0xffff
    mov bp, decoy
    shl word [es:bp+2], 1
    jno failed
    jnc failed
    jnz failed
    cmp word [sample+2], 0
    jne failed
    cmp word [decoy], 0x1234
    jne failed
    cmp word [decoy+2], 0x5678
    jne failed
    cmp byte [sample-1], '['
    jne failed
    cmp byte [sample+4], ']'
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db '['
sample dw 1, 0x8000
    db ']'
    times 11 db 0
decoy dw 0x1234, 0x5678
message db 'ES SHL OK', 13, 10, '$'
