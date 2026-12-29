cpu 8086
bits 16
org 100h

    mov ax, cs
    inc ax
    mov es, ax
    mov bx, item - 2
    stc
    test word [es:bx+2], 20h
    jc fail
    jz fail
    js fail
    jp fail
    jo fail
    mov bp, item
    test word [es:bp], 8000h
    jns fail
    jnp fail
    test word [bx+2], 20h
    jnz fail
    cmp word [es:bx+2], 8020h
    jne fail
    mov dx, msg
    mov ah, 9
    int 21h
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
msg db 'ES WORD TEST OK',13,10,'$'
align 2
db 0
item dw 0
times 14 db 0
dw 8020h
