cpu 8086
bits 16
org 0x100

    mov dx, cs
    inc dx
    mov ds, dx
    inc dx
    mov ss, dx
    mov bx, sample
    mov word [bx], 0x1234
    mov ax, 0x73
    stc
    cmp ax, [cs:bx]
    jz equal
    jmp failed
equal:
    jc failed
    mov bp, sample+4
    mov word [bp-4], 0x5678
    mov ax, 0x8000
    cmp ax, [cs:bp-4]
    jz failed
    jno failed
    jc failed
    cmp ax, 0x8000
    jne failed
    cmp word [bx], 0x1234
    jne failed
    cmp word [bp-4], 0x5678
    jne failed
    mov dx, cs
    mov ss, dx
    push cs
    pop ds
    cmp word [bx], 0x73
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

align 2, db 0
    db 0
sample dw 0x73
    times 14 db 0
    dw 0x1234
    times 14 db 0
    dw 0x5678
message db 'CS WORD CMP OK',13,10,'$'
