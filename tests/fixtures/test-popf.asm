cpu 8086
bits 16
org 100h

    mov si, sp
    mov ah, 4eh
    mov dx, mask
    xor cx, cx
    int 21h
    pushf
    cmp ax, 12h
    jne failed
    clc
    popf
    jnc failed
    pushf
    mov ax, 3700h
    int 21h
    clc
    popf
    jc restored
failed:
    mov ax, 4c01h
    int 21h
restored:
    cmp sp, si
    jne failed
    xor ax, ax
    pushf
    stc
    popf
    jc failed
    jnz failed
    mov dx, message
    mov ah, 9
    int 21h
    ret
mask db '*.*',0
message db 'POPF OK',13,10,'$'
