cpu 8086
bits 16
org 0x100

    mov si, ds
    mov dx, [0x2c]          ; follow the PSP pointer, not a fixed segment
    mov ds, dx
    cmp word [0], 0         ; empty variable list
    jne failed
    cmp word [14], 0        ; terminator and pad byte
    jne failed

    mov dx, 4               ; write the path directly from the environment
    mov bx, 1
    mov cx, 10
    mov ah, 0x40
    int 0x21
    jc failed
    cmp ax, cx
    jne failed
    cmp word [2], 1         ; still the string count, not PSP:0002
    jne failed

    mov ds, si              ; local data is back in the COM segment
    mov dx, newline
    mov ah, 0x09
    int 0x21
    ret

failed:
    mov ax, 0x4c01
    int 0x21

newline db 13, 10, '$'
