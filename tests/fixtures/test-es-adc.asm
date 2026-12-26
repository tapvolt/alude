cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES is one paragraph below DS and SS
    mov bx, decoy - 0x0e
    xor dx, dx
    adc dx, [es:bx+0x0e]   ; 26 13 57 0E, incoming CF clear
    jc failed
    cmp dx, 0x25de
    jne failed

    mov bp, decoy
    mov ax, 0xffff
    mov dx, 0x7fff
    add ax, 1
    adc dx, [es:bp+2]      ; Propagate the low carry through an odd ES word
    jno failed
    jc failed
    jns failed
    jnp failed
    cmp dx, 0x8000
    jne failed
    cmp ax, 0
    jne failed
    cmp word [sample], 0x25de
    jne failed
    cmp word [sample+2], 0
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
    db '['
sample dw 0x25de, 0
    times 12 db 0
decoy dw 0x1234, 1
message db 'ES ADC OK', 13, 10, '$'
