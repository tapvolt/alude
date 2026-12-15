cpu 8086
bits 16
org 0x100

    mov ah, 0x02
    xor cx, cx
    mov cl, [0x80]
    jcxz .newline
    dec cx              ; skip just the first separator
    jcxz .newline
    mov si, 0x82
.print:
    mov dl, [si]
    int 0x21
    inc si
    loop .print
.newline:
    mov dl, 13
    int 0x21
    mov dl, 10
    int 0x21
    ret
