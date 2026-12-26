cpu 8086
bits 16
org 0x100

    xor ax, ax          ; CF clear, ZF set
    stc
    jnc failed
    jnz failed          ; STC must preserve ZF
    stc                 ; already set
    jc carry_set
    jmp short failed

carry_set:
    mov dx, 0           ; preserve carry for ADC
    adc dx, byte 0
    jc failed
    cmp dx, 1
    jne failed

    cmc                 ; equal CMP left CF clear and ZF set
    jnc failed
    jnz failed
    cmc
    jc failed
    jnz failed

    mov bx, 3
    cmp bx, 3           ; CF clear
    cmc
    rcr bx, 1           ; 8001h, CF set
    shr bx, 1           ; 4000h, CF set
    jnc failed
    cmp bx, 0x4000
    jne failed

    xor ax, ax
    stc
    clc
    jc failed
    clc
    jnz failed
    jnc carry_clear
    jmp short failed

carry_clear:
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                 ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

message db 'STC OK', 13, 10, '$'
