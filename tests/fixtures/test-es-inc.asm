cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; ES is one paragraph below DS and SS
    mov bx, decoy
    stc
    inc byte [es:bx]        ; 26 FE 07
    jnc failed
    jz failed
    cmp byte [sample], 1
    jne failed
    mov bp, bx
    clc
    inc byte [es:bp+1]      ; FFh wraps to zero without setting carry
    jc failed
    jnz failed
    cmp word [sample], 1
    jne failed
    cmp word [decoy], 0x5a43
    jne failed
    cmp byte [sample-1], '['
    jne failed
    cmp byte [sample+2], ']'
    jne failed
    mov bx, word_decoy - 12
    stc
    inc word [es:bx+12]     ; 26 FF 47 0C, zero becomes one
    jnc failed
    jz failed
    cmp word [counter], 1
    jne failed
    mov bp, word_decoy
    clc
    inc word [es:bp+2]
    jc failed
    jnz failed
    cmp word [counter+2], 0
    jne failed
    cmp word [word_decoy], 0x1234
    jne failed
    cmp word [word_decoy+2], 0x5678
    jne failed
    cmp byte [counter-1], '['
    jne failed
    cmp byte [counter+4], ']'
    jne failed

    jmp short adjust
failed:
    mov ax, 0x4c01
    int 0x21
adjust:
    mov bx, word_decoy - 2
    stc
    dec word [es:bx+4]      ; 26 FF 4F 04
    js negative
    jmp failed
negative:
    jnc failed
    cmp word [counter+2], 0xffff
    jne failed
    clc
    dec word [es:bp]
    jc failed
    jnz failed
    cmp word [counter], 0
    jne failed
    cmp word [word_decoy], 0x1234
    jne failed
    cmp word [word_decoy+2], 0x5678
    jne failed
    cmp byte [counter-1], '['
    jne failed
    cmp byte [counter+4], ']'
    jne failed

    mov dx, message
    mov ah, 9
    int 0x21
    ret

align 2, db 0
    db '['
sample db 0, 0xff, ']'
    times 13 db 0
decoy dw 0x5a43
align 2, db 0
    db '['
counter dw 0, 0xffff
    db ']'
    times 11 db 0
word_decoy dw 0x1234, 0x5678
message db 'ES INC OK', 13, 10, '$'
