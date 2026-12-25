cpu 8086
bits 16
org 0x100

    mov bp, sp
    mov cx, 0x1204          ; count is CL alone
    mov ax, 0x8236
    add ax, 0x1000
    shr ax, cl              ; bytes to whole paragraphs
    jc failed
    jz failed
    inc ax
    cmp ax, 0x0924
    jne failed

    mov bx, 0x1000
    shl bx, cl              ; 64 KiB wraps to a zero word, with carry
    jnc failed
    jnz failed
    cmp bx, 0
    jne failed
    cmp cx, 0x1204
    jne failed

    mov cx, 0x8001
    shl cx, cl              ; original CL=1, result CL=2
    jno failed
    jnc failed
    jz failed
    cmp cx, 2
    jne failed
    cpu 186
    mov cx, 1
    shl cx, 4               ; C1 E1 04
    cmp cx, 0x10
    jne failed
    push byte -128
    pop ax
    cmp ax, 0xff80
    jne failed
    cpu 8086
    cmp sp, bp
    jne failed
    cmp word [bp], 0        ; entry return word through SS
    jne failed
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db 'SHIFT CL OK', 13, 10, '$'
