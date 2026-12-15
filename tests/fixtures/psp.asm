cpu 8086
bits 16
org 0x100

; Binary CLI probe: dump the count, counted bytes, terminator and entry byte.
    xor cx, cx          ; opcode 31h ('1') survives text console capture
    mov ah, 0x02
    mov cl, [0x80]
    add cx, 2
    mov si, 0x80
.dump:
    mov dl, [si]
    int 0x21
    inc si
    loop .dump
    mov dl, [0x100]
    int 0x21

    ; Append both bytes of the program block's exclusive end at PSP:0002.
    mov bx, 1
    mov dx, 2
    mov cx, 2
    mov ah, 0x40
    int 0x21
    ret
