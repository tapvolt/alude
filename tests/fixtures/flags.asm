bits 16
org 0x100

    mov ax, 0xffff
    add ax, 1
    jnc failed
    jnz failed
    jo failed

    mov al, 0x7f
    add al, 1
    jno failed
    jns failed

    mov ax, 0
    sub ax, 1
    jnc failed
    js signed_ok
    jmp short failed

signed_ok:
    mov ax, 3
    cmp ax, 5
    jae failed
    jb unsigned_ok
    jmp short failed

unsigned_ok:
    mov ax, 5
    cmp ax, 5
    jne failed
    jle ordered_ok
    jmp short failed

ordered_ok:
    mov dx, passed
    mov ah, 0x09
    int 0x21
    int 0x20

failed:
    mov ax, 0x4c01
    int 0x21

passed: db 'CPU flag tests passed', 13, 10, '$'
