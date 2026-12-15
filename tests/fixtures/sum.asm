bits 16
org 0x100

    mov cx, 10
    xor bx, bx
.sum:
    add bx, cx
    loop .sum

    mov ax, bx
    mov dl, '0'
.tens:
    cmp ax, 10
    jb .print_tens
    sub ax, 10
    inc dl
    jmp short .tens
.print_tens:
    push ax
    mov ah, 0x02
    int 0x21
    pop ax
    add al, '0'
    mov dl, al
    mov ah, 0x02
    int 0x21
    int 0x20
