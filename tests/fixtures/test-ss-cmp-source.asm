cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bx, sample
    xor dx, dx
    cmp dx, [ss:bx]
    jb below
    jmp failed
below:
    jz failed
    mov dx, 10
    stc
    cmp dx, [ss:bx]
    jne failed
    jc failed
    mov bp, sample+2
    mov dx, 8000h
    cmp dx, [ss:bp]
    jno failed
    jc failed
    cmp word [bx], 0
    jne failed
    cmp word [es:bx], 0ffffh
    jne failed
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
msg db 'SS CMP SOURCE OK',13,10,'$'
align 2, db 0
    db 0
sample dw 10,1
    times 12 db 0
    dw 0
    times 14 db 0
    dw 0ffffh
