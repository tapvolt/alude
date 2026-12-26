cpu 8086
bits 16
org 0x100

    mov dx, 0
    clc
    adc word [0x13a8], dx   ; 11 16 A8 13
    jnz failed
    jc failed
    mov word [0x13a8], 0x7fff
    mov ax, 0xffff
    add ax, 1
    adc word [0x13a8], dx
    jno failed
    jnc check_sum
failed:
    mov ax, 0x4c01
    int 0x21
check_sum:
    cmp word [0x13a8], 0x8000
    jne failed
    cmp dx, 0
    jne failed
    cmp ax, 0
    jne failed
    mov bp, 0x13a8
    stc
    adc word [bp+1], bp
    cmp word [0x13a9], 0x1429
    jne failed
    cmp byte [0x13a8], 0
    jne failed
    cmp byte [0x13ab], 0
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
message db 'ADC DEST OK', 13, 10, '$'
