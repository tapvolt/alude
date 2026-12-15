bits 16
org 0x100

    mov bx, 0x1234
    call outer
    mov ax, bx
    cmp ax, 0x1234
    jne failed
    mov dx, passed
    mov ah, 0x09
    int 0x21
    int 0x20

outer:
    push bx
    call inner
    pop bx
    ret

inner:
    push ax
    mov ax, 0
    inc ax
    pop ax
    ret

failed:
    mov ax, 0x4c01
    int 0x21

passed: db 'Subroutine test passed', 13, 10, '$'
