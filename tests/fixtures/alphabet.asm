bits 16
org 0x100

    mov cx, 26
    mov dl, 'A'
.letter:
    mov ah, 0x02
    int 0x21
    inc dl
    loop .letter
    int 0x20
