cpu 8086
bits 16
org 0x100

    mov bx, 0x7f00
    stc
    db 0x12, 0xfb           ; ADC BH,BL in register-destination direction
    jno failed
    jc failed
    jns failed
    cmp bx, 0x8000
    jne failed
    mov ax, 0xff00
    stc
    db 0x12, 0xe0           ; ADC AH,AL
    jnc failed
    jnz failed
    jo failed
    mov ds, [0x2c]
    mov bp, field+2
    mov dx, 0xf05a
    stc
    adc dh, [bp-2]
    jnc failed
    jnz failed
    cmp dx, 0x005a
    jne failed
    cmp byte [bp-2], 0x0f
    jne failed
    push cs
    pop ds
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
    db 0x80
    times 15 db 0
field db 0x0f
message db 'ADC BYTE OK', 13, 10, '$'
