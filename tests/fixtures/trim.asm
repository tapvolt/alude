cpu 8086
bits 16
org 0x100

    mov bx, line
    xor si, si
.skip:
    cmp byte [bx+si], ' '
    lea si, [si+1]       ; advance without changing ZF
    je .skip
    lea dx, [bx+si-1]    ; DS:DX points at the first non-space
    mov ah, 0x09
    int 0x21
    ret

line: db '   Left trimmed', 13, 10, '$'
