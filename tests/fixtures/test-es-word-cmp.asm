cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES is one paragraph below DS and SS
    mov bx, decoy - 6
    xor dx, dx
    stc
    cmp dx, [es:bx+6]       ; 26 3B 57 06
    jae no_borrow
    jmp short failed
no_borrow:
    jne failed
    mov bp, decoy
    mov dx, 0x8000
    cmp dx, [es:bp+2]       ; 8000h - 1 gives signed overflow
    jno failed
    jc failed
    cmp dx, 0x8000
    jne failed
    cmp word [sample+2], 1
    jne failed
    mov bx, decoy - 12
    mov ax, 1
    cmp [es:bx+12], ax      ; 26 39 47 0C, zero minus one
    jl less
    jmp short failed
less:
    jnc failed
    cmp ax, 1
    jne failed
    cmp word [sample], 0
    jne failed
    cmp ax, [es:bx+12]      ; reverse the same operands
    jl failed
    jc failed

    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
sample dw 0, 1
    times 12 db 0
decoy dw 1, 0x8000
message db 'ES WORD CMP OK', 13, 10, '$'
