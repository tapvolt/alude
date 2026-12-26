cpu 8086
bits 16
org 0x100

; The first request ends inside Alpha. Keep the duplicate in BP while
; CX:DX holds the signed displacement from the shared input position.
    xor bx, bx
    mov dx, buffer
    mov cx, 4096
    mov ah, 0x3f
    int 0x21
    jc failed
    cmp ax, 4096
    jne failed
    cmp word [buffer+4094], 0x6c41
    jne failed
    mov ah, 0x45
    int 0x21
    jc failed
    cmp ax, 3
    jb failed
    mov bp, ax
    mov bx, bp
    mov cx, 0xffff
    mov dx, 0xfffe
    mov ax, 0x4201
    int 0x21
    jc seek_error
    cmp byte [0x80], 0
    jne failed
    test dx, dx
    jnz failed
    cmp ax, 4094
    jne failed
    jmp short read_tail

seek_error:
    cmp byte [0x80], 0
    je failed
    test ax, ax
    jz failed

; Echo through EOF so the CLI can compare embedded NUL, Ctrl-Z and high bytes.
read_tail:
    xor bx, bx
    mov dx, buffer
    mov cx, 32
    mov ah, 0x3f
    int 0x21
    jc failed
    test ax, ax
    jz done
    cmp ax, cx
    ja failed
    mov cx, ax
    mov bx, 1
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    jmp short read_tail
done:
    ret
failed:
    mov ax, 0x4c02
    int 0x21

buffer times 4096 db 0
