cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov si, ds
    xor ax, ax              ; set ZF
    mov ax, 0x1234
    stc
    xchg ax, [first]
    jnc failed
    jnz failed
    cmp ax, 0xabcd
    jne failed
    cmp word [first], 0x1234
    jne failed

    mov ds, [0x2c]          ; one paragraph below SS: DS:BP names decoy
    mov bp, second
    xchg bp, [bp]           ; write the original BP to its own slot
    cmp bp, 0x5678
    jne failed
    mov ds, si
    cmp word [second], second
    jne failed
    cmp word [decoy], 0x9abc
    jne failed
    cmp byte [first-1], '['
    jne failed
    cmp byte [first+2], ']'
    jne failed
    cmp byte [second-1], '['
    jne failed
    cmp byte [second+2], ']'
    jne failed
    cmp sp, bx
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
first  dw 0xabcd
       db ']'
       db 0
decoy  dw 0x9abc
       times 13 db 0
       db '['
second dw 0x5678
       db ']'
message db 'XCHG MEM OK', 13, 10, '$'
