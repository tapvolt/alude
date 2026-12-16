cpu 8086
bits 16
org 0x100

    mov si, ds
    mov bx, sp
    push ds
    mov ds, [0x2c]          ; follow PSP:002C to the environment
    cmp word [2], 1         ; one string follows the empty variable list
    jne failed
    cmp word [4], 'C:'      ; start of the guest path
    jne failed
    pop ds
    mov ax, ds
    cmp ax, si
    jne failed
    cmp sp, bx
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; original return word leads to PSP:0000

failed:
    mov ax, 0x4c01
    int 0x21

message db 'DS STACK OK', 13, 10, '$'
