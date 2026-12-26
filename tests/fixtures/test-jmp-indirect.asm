cpu 8086
bits 16
org 0x100

    mov bx, sp
    xor dx, dx              ; ZF set
    stc
    mov ax, via_ax
    jmp ax
    jmp short failed

via_ax:
    jnc failed
    jnz failed
    cmp sp, bx
    jne failed
    cmp ax, via_ax
    jne failed

    mov ax, via_slot
    push ax
    pop word [slot]         ; replace the failure offset in an odd DS word
    jmp word [slot]
    jmp short failed

via_slot:
    cmp sp, bx
    jne failed
    mov si, ds
    mov ds, [0x2c]          ; DS:BP now aliases decoy, one paragraph below SS:BP
    mov bp, second
    jmp word [bp+0]

failed:
    mov ax, 0x4c01
    int 0x21

via_bp:
    mov ds, si
    cmp sp, bx
    jne failed
    cmp word [slot], via_slot
    jne failed
    cmp word [second], via_bp
    jne failed
    cmp byte [slot-1], '['
    jne failed
    cmp byte [slot+2], ']'
    jne failed
    cmp byte [second-1], '['
    jne failed
    cmp byte [second+2], ']'
    jne failed

    stc
    jmp far [pointer]
    jmp short failed
alias:
    jnc failed
    mov ax, cs
    cmp ax, 0x0201
    jne failed
    cmp sp, bx
    jne failed

    jmp 0x0200:restored
restored:
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; original return word leads to PSP:0000

align 2, db 0
       db '['
slot   dw failed
       db ']'
decoy  dw failed
       times 13 db 0
       db '['
second dw via_bp
       db ']'
pointer dw alias - 16, 0x0201
message db 'JMP INDIRECT OK', 13, 10, '$'
