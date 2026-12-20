cpu 8086
bits 16
org 0x100

    xor ax, ax
    stc                     ; CF and ZF set
    mov word [slot], 0xb45a
    jnc failed
    jnz failed

    mov si, ds
    mov ds, [0x2c]          ; DS is now one paragraph below SS
    mov bp, second+2
    cmp bp, 0               ; CF and ZF clear
    mov word [bp-2], 0x39e7 ; DS:[BP-2] would overwrite slot
    jc failed
    jz failed
    mov ds, si

    ; Read back through direct byte operands, not the store addressing mode.
    cmp byte [slot-1], '['
    jne failed
    cmp byte [slot], 0x5a
    jne failed
    cmp byte [slot+1], 0xb4
    jne failed
    cmp byte [slot+2], ']'
    jne failed
    cmp byte [second-1], '['
    jne failed
    cmp byte [second], 0xe7
    jne failed
    cmp byte [second+1], 0x39
    jne failed
    cmp byte [second+2], ']'
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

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
message db 'MOV IMM MEM OK', 13, 10, '$'
