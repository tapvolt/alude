cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov es, ax
    mov si, samples
    mov di, si
    mov cx, 0
    cld
    stc
    cmpsb
    jne failed
    jc failed
    cmp cx, 0
    jne failed
    cmp si, samples+1
    jne failed
    cmp di, si
    jne failed
    mov cx, 12
    std
    cmpsb
    cld
    jnc failed
    jz failed
    cmp cx, 12
    jne failed
    cmp si, samples
    jne failed
    cmp di, si
    jne failed
    mov dx, msg
    mov ah, 9
    int 21h
    ret
failed:
    mov ax, 4c01h
    int 21h
samples db 43h, 1
    times 14 db 0
    db 43h, 2
msg db 'CMPSB OK',13,10,'$'
