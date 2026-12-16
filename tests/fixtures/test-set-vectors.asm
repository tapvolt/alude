cpu 8086
bits 16
org 0x100

    push ds
    mov ax, 0x3500
    int 0x21
    mov si, bx              ; save vector 00h in DI:SI
    mov di, es
    inc ax
    int 0x21
    mov bp, bx              ; save neighbour 01h in CX:BP
    mov cx, es

    mov dx, 0x0236          ; DS is still CS; no handler is executed
    mov ax, 0x2500
    int 0x21
    xor dx, dx
    mov ds, dx
    mov ah, 0x35
    int 0x21
    cmp bx, 0x0236
    jne failed
    mov ax, es
    mov dx, cs
    cmp ax, dx
    jne failed

    mov ax, 0x3501
    int 0x21
    cmp bx, bp
    jne failed
    mov ax, es
    cmp ax, cx
    jne failed

    mov ds, di              ; restore the original pair, even though unmapped
    mov dx, si
    mov ax, 0x2500
    int 0x21
    mov ah, 0x35
    int 0x21
    cmp bx, si
    jne failed
    mov ax, es
    cmp ax, di
    jne failed
    pop ds

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

message db 'SET VECTORS OK', 13, 10, '$'
