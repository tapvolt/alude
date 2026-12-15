bits 16
org 0x100

    mov cx, 9
    mov dl, '1'
.count:
    mov ah, 0x02
    int 0x21
    inc dl
    loop .count
    int 0x20
