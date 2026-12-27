cpu 8086
bits 16
org 100h

    mov bx, sp
    mov bp, sp
    xor ax, ax
    push ax
    stc
    wait
    db 0xdb, 0xe3           ; register ESC (FNINIT with 8087)
    wait
    db 0xd9, 0x7e, 0xfe     ; memory ESC (FNSTCW with 8087)
    wait
    pop ax
    jnc failed
    cmp ah, 3
    jne absent
failed:
    mov ax, 0x4c01
    int 0x21
absent:
    cmp ax, 0
    jne failed
    cmp bx, sp
    jne failed
    mov dx, message
    mov ah, 9
    int 0x21
    ret
message db 'ESC OK',13,10,'$'
