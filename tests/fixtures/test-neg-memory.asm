cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov ds, ax
    inc ax
    mov es, ax
    mov bp, 90e8h
    clc
    neg word [bp-0eh]
    jnc fail
    jo fail
    js fail
    jnp fail
    cmp word [bp-0eh], 1dh
    jne fail
    mov bx, 90dah
    cmp word [bx], 1234h
    jne fail
    cmp word [es:bx], 5678h
    jne fail
    neg word [bx]
    cmp word [bx], 0edcch
    jne fail
    neg word [zero]
    jc fail
    jnz fail
    neg word [minimum]
    jno fail
    jnc fail
    cmp word [minimum], 8000h
    jne fail
    push cs
    pop ds
    mov dx, msg
    mov ah, 9
    int 21h
    ret
fail:
    mov ax, 4c01h
    int 21h
msg db 'NEG MEM OK',13,10,'$'
times 90dah-100h-($-$$) db 0
    dw 0ffe3h
    times 14 db 0
    dw 1234h
    db 0
    dw 0,8000h
    times 9 db 0
    dw 5678h
zero equ 90ddh
minimum equ 90dfh
