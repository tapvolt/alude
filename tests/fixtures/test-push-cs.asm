cpu 8086
bits 16
org 0x100

    mov bx, sp
    mov dx, cs
    mov si, ds
    mov ds, [0x2c]          ; environment, one paragraph below SS
    xor cx, cx              ; ZF set, no callee marker yet
    stc
    mov ax, callee
    push cs
    call ax
after_call:
    pop ax                  ; near RET left the saved CS on the stack
    cmp ax, dx
    jne failed
    cmp cx, 1
    jne failed
    cmp sp, bx
    jne failed
    mov ds, si
    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; untouched entry word returns to PSP:0000

callee:
    jnc failed
    jnz failed
    mov bp, sp
    cmp word [bp+0], after_call
    jne failed
    cmp [bp+2], dx
    jne failed
    mov cx, 1
    ret

failed:
    mov ax, 0x4c01
    int 0x21

message db 'PUSH CS OK', 13, 10, '$'
