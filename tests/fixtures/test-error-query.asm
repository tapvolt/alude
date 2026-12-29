cpu 8086
bits 16
org 100h

%macro query 3
    mov bx, 0
    mov ax, 59a5h
    mov cx, 0ffffh
    pushf
    pop si
    stc
    int 21h
    pushf
    pop bp
    and si, 0fffeh
    cmp si, bp
    jne fail
    cmp ax, %1
    jne fail
    cmp bx, %2
    jne fail
    cmp cx, %3 | 0ffh
    jne fail
%endmacro

    mov dx, 0a55ah
    mov di, 0ffffh
    mov es, di
    stc
    query 0, 0, 0
    mov dx, pattern
    mov cx, 8
    mov ah, 4eh
    int 21h
    jnc fail
    cmp ax, 18
    jne fail
    mov dx, 0a55ah
    stc
    query 18, 0803h, 0200h
    cmp dx, 0a55ah
    jne fail
    mov ax, es
    cmp ax, di
    jne fail
    cmp di, 0ffffh
    jne fail
    mov ax, 4400h
    mov bx, 1
    int 21h
    jc fail
    query 18, 0803h, 0200h
    mov bx, 0ffffh
    mov ah, 3eh
    int 21h
    jnc fail
    query 6, 0704h, 0100h
    mov ah, 4fh
    int 21h
    jnc fail
    query 18, 0803h, 0200h
    mov bx, 0ffffh
    mov ah, 48h
    int 21h
    jnc fail
    query 8, 0104h, 0500h
    mov ax, 4c00h
    int 21h
fail:
    mov ax, 4c01h
    int 21h
pattern db '*.*',0
