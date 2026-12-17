cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov ax, 0x1234
    push ax
    xor dx, dx              ; ZF set
    stc
    pop word [slot]
    jnc failed
    jnz failed
    cmp sp, bx
    jne failed
    cmp word [slot], 0x1234
    jne failed

    mov si, ds
    mov ds, [0x2c]          ; one paragraph below SS
    mov bp, second
    mov ax, 0xabcd
    push ax
    pop word [bp+0]         ; SS:BP, not DS:BP (which aliases slot)
    mov ds, si
    cmp sp, bx
    jne failed
    cmp word [second], 0xabcd
    jne failed
    cmp word [slot], 0x1234
    jne failed
    cmp byte [slot-1], '['
    jne failed
    cmp byte [slot+2], ']'
    jne failed
    cmp byte [second-1], '['
    jne failed
    cmp byte [second+2], ']'
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; original return word leads to PSP:0000

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
       db '['
slot   dw 0
       db ']'
       times 12 db 0
       db '['
second dw 0
       db ']'
message db 'POP MEM OK', 13, 10, '$'
