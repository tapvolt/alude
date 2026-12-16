cpu 8086
bits 16
org 0x100

    push ds
    mov ds, [0x2c]          ; keep DS distinct from CS and the result in ES
    mov si, ds
    mov dx, 0x3500
query:
    mov ax, dx
    mov es, dx
    mov bx, 0xffff
    cmp dx, bx              ; set carry before every query
    int 0x21
    jnc failed
    cmp ax, dx
    jne failed
    cmp bh, 0
    jne failed
    cmp bl, dl
    jne failed
    mov ax, es
    cmp ax, 0xf000
    jne failed
    mov ax, ds
    cmp ax, si
    jne failed
    inc dx
    cmp dx, 0x3600          ; queried 00h through FFh
    jne query
    pop ds

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; return through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

message db 'VECTORS OK', 13, 10, '$'
