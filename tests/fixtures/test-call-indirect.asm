cpu 8086
bits 16
org 0x100

    mov bx, sp
    xor dx, dx              ; ZF set, no callee marker yet
    stc
    mov ax, via_ax
    call ax
after_ax:
    cmp sp, bx
    jne failed
    cmp dx, 1
    jne failed

    call word [slot]
after_slot:
    cmp sp, bx
    jne failed
    cmp dx, 2
    jne failed

    mov si, ds
    mov ds, [0x2c]          ; DS:BP aliases decoy, one paragraph below SS:BP
    mov bp, second
    call word [bp+0]
after_bp:
    mov ds, si
    cmp sp, bx
    jne failed
    cmp dx, 3
    jne failed
    jmp short verify

failed:
    mov ax, 0x4c01
    int 0x21

via_ax:
    jnc failed
    jnz failed
    cmp ax, via_ax
    jne failed
    mov bp, sp
    cmp word [bp+0], after_ax
    jne failed
    mov dx, 1
    ret

via_slot:
    mov bp, sp
    cmp word [bp+0], after_slot
    jne failed
    mov dx, 2
    ret

via_bp:
    mov bp, sp
    cmp word [bp+0], after_bp
    jne failed
    mov dx, 3
    ret

verify:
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
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

align 2, db 0
       db '['
slot   dw via_slot
       db ']'
decoy  dw failed
       times 13 db 0
       db '['
second dw via_bp
       db ']'
message db 'CALL INDIRECT OK', 13, 10, '$'
