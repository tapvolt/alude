cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov si, ds
    xor ax, ax              ; set ZF and CF before both pushes
    stc
    push word [first]
    mov ds, [0x2c]          ; DS:BP now points to first, not second
    mov bp, second
    push word [bp]
    pop dx
    pop ax
    mov ds, si
    jnc failed
    jnz failed
    cmp dx, 0xabcd
    jne failed
    cmp ax, 0x1234
    jne failed
    cmp sp, bx
    jne failed
    cmp [first], ax
    jne failed
    cmp [second], dx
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
first  dw 0x1234
       db ']'
       times 12 db 0
       db '['
second dw 0xabcd
       db ']'
message db 'PUSH RM OK', 13, 10, '$'
