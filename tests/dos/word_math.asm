; Independent CS override and 8-bit unsigned multiply exercise.
cpu 8086
bits 16
org 100h
    mov ax,cs
    inc ax
    mov ds,ax
    mov dx,0311h
    mov ax,0007h
    mov word [cs:number],0010h
    inc word [cs:number]
    cmp byte [cs:number],11h
    jne bad
    or byte [cs:number],80h
    test byte [cs:number],80h
    jz bad
    mov [cs:number+1],al
    mov ax,[cs:number]
    cmp ax,0791h
    jne bad
    mov al,[cs:number+1]
    mul dh
    jc bad
    cmp ax,21
    jne bad
    mov al,255
    mul al
    jnc bad
    jno bad
    cmp ax,65025
    jne bad
    cmp dx,0311h
    jne bad
    mov ax,[number]
    cmp ax,7777h
    jne bad
    mov ax,4c00h
    int 21h
bad:
    mov ax,4c01h
    int 21h
align 2
db 33h
number dw 0
times 14 db 0
dw 7777h
