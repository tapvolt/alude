cpu 8086
bits 16
org 0x100

    cld
    mov si, source
    mov ax, 0x5a00
    lodsb
    cmp ax, 0x5a31
    jne failed
    cmp si, first
    jne failed
    lodsw
    cmp ax, 0xb742
    jne failed
    cmp si, second
    jne failed

    ; DF changes the next SI, not the byte order of the current word.
    std
    lodsw
    cmp ax, 0x936e
    jne failed
    cmp si, first
    jne failed
    lodsb
    cld
    cmp ax, 0x9342
    jne failed
    cmp si, source
    jne failed

    mov bx, 1
    mov dx, message
    mov cx, message_end - message
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    ret

failed:
    cld
    mov ax, 0x4c01
    int 0x21

align 2, db 0
source: db 0x31
first:  db 0x42, 0xb7          ; both words start at odd offsets
second: db 0x6e, 0x93
message: db 'LODS OK', 13, 10
message_end:
