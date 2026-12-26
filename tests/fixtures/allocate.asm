cpu 8086
bits 16
org 0x100

    mov si, [2]
    mov bx, 0xffff
    mov ah, 0x48
    int 0x21
    jnc failed
    cmp ax, 8
    jne failed
    or bx, bx
    jnz failed

    mov bx, 0x80
    mov ah, 0x4a
    int 0x21
    jc failed
    mov bx, 2
    mov ax, 0x4800
    stc
    int 0x21
    jc failed
    cmp ax, 0x0280
    jne failed
    mov es, ax
    mov bx, 0x0200          ; Grow the two-paragraph auxiliary in place.
    mov ax, 0x4aab
    stc
    int 0x21
    jc failed
    cmp ax, 0x4aab
    jne failed
    mov bx, 3
    int 0x21
    jc failed
    mov di, 31
    mov al, 0x55
    stosb
    cmp al, [es:bx+28]
    jne failed
    cmp si, [2]
    jne failed
    mov bx, 1
    mov ah, 0x48
    int 0x21
    jc failed
    cmp ax, 0x0283          ; First free paragraph after the shrink.
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
failed:
    mov ax, 0x4c01
    int 0x21
message db 'ALLOC OK',13,10,'$'
