cpu 8086
bits 16
org 0x100

; Exercise a saved input stream while handle zero is occupied by stderr.
    mov dx, separator
    mov ah, 9
    int 0x21
    xor bx, bx
    mov ah, 0x45
    int 0x21
    jc fail
    mov bp, ax
    mov ah, 0x3e
    int 0x21
    jc fail
    mov bx, 2
    mov ah, 0x45
    int 0x21
    jc fail
    or ax, ax
    jnz fail

; Small reads force a refill in the two-line case.
refill:
    mov bx, bp
    mov dx, buffer
    mov cx, 4
    mov ah, 0x3f
    int 0x21
    jc fail
    or ax, ax
    jz done
    mov cx, ax
    mov si, buffer
emit:
    lodsb
    mov dl, al
    mov ah, 2
    int 0x21
    loop emit
    jmp refill
fail:
    hlt
done:
    int 0x20

separator db 13, 10, '$'
buffer times 4 db 0
