; Original 8086 adapter query: unrelated register bits are deliberately set.
cpu 8086
bits 16
org 100h
    mov ax,1234h
    mov bx,0ff10h
    mov cx,0ffffh
    mov dx,5678h
    stc
    int 10h
    jnc fail
    cmp ax,1234h
    jne fail
    or bx,bx
    jne fail
    cmp cx,7
    jne fail
    cmp dx,5678h
    jne fail
    mov ax,40h
    mov ds,ax
    test byte [87h],8
    jnz fail
    mov ax,[87h]
    cmp ax,0700h
    jne fail
    mov ax,0f000h
    mov es,ax
    mov di,0fffeh
    mov al,[es:di]
    cmp al,0feh
    jne fail
    mov ax,4c00h
    int 21h
fail:
    mov ax,4c01h
    int 21h
