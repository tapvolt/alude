cpu 8086
bits 16
org 0x100

    mov dx, cs
    mov [cs:saved_cs], dx
    mov ah, 0x30
    int 0x21                ; 0109h: AL starts at zero
    cmp al, 3
    jne failed
    cmp ah, 30              ; decimal minor version
    jne failed
    cmp dx, [saved_cs]
    jne failed
    cmp dx, 0x0200
    jne failed

    mov bx, 0x1234
    mov cx, 0xabcd
    cmp bx, cx              ; set carry
    mov ax, 0x30ff          ; nonzero AL must not select a different reply
    int 0x21
    jnc failed
    cmp ax, 0x1e03
    jne failed
    or bx, cx
    jnz failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

saved_cs dw 0
message db 'DOS 3.30', 13, 10, '$'
