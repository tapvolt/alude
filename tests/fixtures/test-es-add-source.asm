cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES one paragraph below DS and SS
    mov si, decoy - 30
    xor ax, ax
    stc
    add ax, [es:si+30]      ; 26 03 44 1E, incoming carry ignored
    jc failed
    jz failed
    cmp ax, 0x00f8
    jne failed
    mov bp, decoy
    mov dx, 0x7fff
    add dx, [es:bp+2]       ; signed overflow without carry
    jno failed
    jc failed
    cmp dx, 0x8000
    jne failed
    cmp word [sample], 0x00f8
    jne failed
    cmp word [sample+2], 1
    jne failed
    cmp word [decoy], 0x1234
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
sample dw 0x00f8, 1
    times 12 db 0
decoy dw 0x1234, 0x8000
message db 'ES ADD OK', 13, 10, '$'
