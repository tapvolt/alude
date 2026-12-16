cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; one paragraph below the PSP
    mov di, scratch + 0x10  ; ES:DI aliases DS:scratch
    mov cx, 0
    cld
    mov al, 'O'
    stosb
    cmp di, scratch + 0x11
    jne failed

    std
    mov al, 'K'
    stosb
    cld
    cmp di, scratch + 0x10
    jne failed
    cmp cx, 0
    jne failed
    cmp byte [scratch - 1], '['
    jne failed
    cmp word [scratch], 'OK'
    jne failed
    cmp byte [scratch + 2], ']'
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

        db '['
scratch db '__', ']'
message db 'STOSB OK', 13, 10, '$'
