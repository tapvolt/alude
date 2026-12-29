; Supply BIOS words 1E61h (a), 4800h (Up), 011Bh (Escape).
; Each key is peeked twice and consumed once. RC 1 = wrong AX,
; RC 2 = empty after a successful peek, RC 3 = key left over.
cpu 8086
bits 16
org 100h
    mov si, keys
again:
    mov ah, 1
    int 16h
    jz again
    cmp ax, [si]
    jne wrong
    mov ah, 1
    int 16h
    jz missing
    cmp ax, [si]
    jne wrong
    xor ah, ah
    int 16h
    cmp ax, [si]
    jne wrong
    add si, 2
    cmp si, last
    jb again
    mov ah, 1
    int 16h
    jnz extra
    mov ax, 4c00h
    int 21h
wrong:
    mov ax, 4c01h
    int 21h
missing:
    mov ax, 4c02h
    int 21h
extra:
    mov ax, 4c03h
    int 21h
keys dw 1e61h,4800h,011bh
last:
