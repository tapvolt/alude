cpu 8086
bits 16
org 0x100

; Echo finite redirected input. A short read is data, not EOF.
read_next:
    xor bx, bx
    mov dx, buffer
    mov cx, capacity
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
    jmp short read_next

done:
    ret                 ; PSP INT 20h
failed:
    mov ax, 0x4c02
    int 0x21

buffer: times 256 db 0
capacity equ $ - buffer
