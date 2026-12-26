cpu 8086
bits 16
org 0x100

    mov ds, [0x2c]
    mov dl, '/'
    mov [cs:marker], dl
    mov al, '/'
    cmp al, [cs:marker]
    jne failed
    add word [cs:count], byte 2
    jnc failed
    cmp word [cs:count], byte 1
    jne failed
    stc
    dec word [cs:count]
    jnc failed
    jnz failed
    mov di, 7
    add di, [cs:marker]
    cmp di, 54
    jne failed
    sub di, [cs:marker]
    cmp di, 7
    jne failed
    cmp word [marker], 0x1234
    jne failed
    cmp word [count], 0x5678
    jne failed
    mov bp, count
    mov word [ds:bp], 0
    mov word [ds:bp-2], 0x4321
    cmp word [marker], 0x4321
    jne failed
    cmp word [count], 0
    jne failed
    cmp word [cs:marker], 47
    jne failed
    push cs
    pop ds
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21

    dw 0x1234, 0x5678
    times 12 db 0
marker dw 0
count dw 0xffff
message db 'CS MATH OK', 13, 10, '$'
