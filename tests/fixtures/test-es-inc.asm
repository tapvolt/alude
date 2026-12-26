cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES is one paragraph below DS and SS
    mov bx, decoy
    stc
    inc byte [es:bx]        ; 26 FE 07
    jnc failed
    jz failed
    cmp byte [sample], 1
    jne failed
    mov bp, bx
    clc
    inc byte [es:bp+1]      ; FFh wraps to zero without setting carry
    jc failed
    jnz failed
    cmp word [sample], 1
    jne failed
    cmp word [decoy], 0x5a43
    jne failed
    cmp byte [sample-1], '['
    jne failed
    cmp byte [sample+2], ']'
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
sample db 0, 0xff, ']'
    times 13 db 0
decoy dw 0x5a43
message db 'ES INC OK', 13, 10, '$'
