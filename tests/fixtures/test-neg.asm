cpu 8086
bits 16
org 0x100

    mov cx, 0
    cmp cx, 1           ; CF set, ZF clear
    neg cx
    jc failed
    jnz failed
    jcxz zero_ok
    jmp short failed

zero_ok:
    mov cx, 1
    neg cx
    jnc failed
    jns failed
    jo failed
    cmp cx, 0xffff
    jne failed

    mov cx, 0x8000      ; only this nonzero input negates to itself
    neg cx
    jno failed
    jnc failed
    cmp cx, 0x8000
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message: db 'NEG OK', 13, 10, '$'
