cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES one paragraph below DS and SS
    mov bx, decoy - 20
    stc
    cmp word [es:bx+20], strict byte 0   ; 26 83 7F 14 00
    jz equal
    jmp short failed
equal:
    jc failed
    mov bp, decoy
    cmp word [es:bp+2], strict byte -128
    jne failed
    cmp word [es:bp+4], strict byte -1
    jne failed
    cmp word [es:bp+6], strict byte 127
    jno failed
    jc failed
    cmp word [sample], 0
    jne failed
    cmp word [sample+6], 0x8000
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
sample dw 0, 0xff80, 0xffff, 0x8000
    times 8 db 0
decoy dw 1, 0x80, 0xff, 0
message db 'ES IMM CMP OK', 13, 10, '$'
