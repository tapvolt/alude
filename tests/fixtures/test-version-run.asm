bits 16
cpu 8086
org 100h

; Request the expected word in a two-byte test tail. Exercise every selector.
mov si, [81h]
mov dx, cs
xor di, di
again:
    mov ax, di
    mov ah, 30h
    mov bx, 0ffffh
    mov cx, 5555h
    stc
    int 21h
    jnc bad
    cmp ax, si
    jne bad
    or bx, cx
    jnz bad
    cmp dx, 200h
    jne bad
    inc di
    cmp di, 256
    jb again
mov ax, 4c00h
int 21h
bad:
mov ax, 4c01h
int 21h
