cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov si, ds
    stc
    dec word [first]        ; 1 -> 0 without clearing carry
    jnc failed
    jnz failed

    xor ax, ax              ; clear carry, set ZF
    mov ds, [0x2c]          ; one paragraph below SS: DS:BP names decoy
    mov bp, second
    dec word [bp]           ; 0 -> FFFFh without setting carry
    jc failed
    jz failed
    jns failed
    mov ds, si

    cmp sp, bx
    jne failed
    cmp word [first], 0
    jne failed
    cmp word [second], -1
    jne failed
    cmp word [decoy], 0x1234
    jne failed
    cmp byte [first-1], '['
    jne failed
    cmp byte [first+2], ']'
    jne failed
    cmp byte [second-1], '['
    jne failed
    cmp byte [second+2], ']'
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
       db '['
first  dw 1
       db ']'
       db 0
decoy  dw 0x1234
       times 13 db 0
       db '['
second dw 0
       db ']'
message db 'DEC MEM OK', 13, 10, '$'
