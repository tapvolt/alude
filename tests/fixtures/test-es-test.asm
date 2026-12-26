cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; One paragraph below DS and SS
    mov bx, decoy - 0x28
    stc
    test byte [es:bx+0x28], 1
    jz clear
failed:
    mov ax, 0x4c01
    int 0x21
clear:
    jc failed
    mov bp, decoy
    test byte [es:bp+1], 1
    jz failed
    test byte [es:bp+1], 0x81
    jns failed
    jnp failed
    cmp word [sample], 0x8100
    jne failed
    cmp word [decoy], 0x0001
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
message db 'ES TEST OK',13,10,'$'
align 2, db 0
sample db 0,0x81
    times 14 db 0
decoy db 1,0
