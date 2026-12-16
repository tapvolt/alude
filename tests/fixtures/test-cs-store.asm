cpu 8086
bits 16
org 0x100

    mov dx, cs
    mov [cs:patched+1], dx  ; 0102h: replace the immediate at odd offset 0109h
    nop
patched:
    mov bx, 0xffff
    cmp bx, dx
    jne failed

    mov bp, message
    mov bx, 0x5343          ; little-endian "CS"
    mov [cs:bp], bx
    mov dx, bp
    mov bx, 1
    mov cx, length
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db '?? OK', 13, 10
length equ $ - message
