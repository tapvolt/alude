cpu 8086
bits 16
org 0x100

    mov es, [0x2c]          ; one paragraph below the PSP
    mov di, scratch + 0x10  ; ES:DI aliases DS:scratch
    cld
    mov al, 0
    mov cx, 4
    rep stosb
    cmp cx, 0
    jne failed
    cmp di, scratch + 0x14
    jne failed
    cmp word [scratch], 0
    jne failed
    cmp word [scratch + 2], 0
    jne failed
    cmp byte [scratch - 1], '['
    jne failed
    cmp byte [scratch + 4], ']'
    jne failed

    dec di                  ; start at the last cleared byte
    std
    mov al, '!'
    mov cx, 2
    rep stosb
    cld
    cmp cx, 0
    jne failed
    cmp di, scratch + 0x11
    jne failed
    cmp word [scratch], 0
    jne failed
    cmp word [scratch + 2], '!!'
    jne failed
    cmp byte [scratch - 1], '['
    jne failed
    cmp byte [scratch + 4], ']'
    jne failed

    mov di, scratch + 0x10
    mov ax, 0x1234
    mov cx, 2
    rep stosw
    cmp word [scratch], ax
    jne failed
    cmp word [scratch + 2], ax
    jne failed
    cmp di, scratch + 0x14
    jne failed

    mov dx, message
    mov ah, 0x09
    int 0x21
    ret                     ; through the PSP

failed:
    mov ax, 0x4c01
    int 0x21

        db '['
scratch db 'ABCD', ']'
message db 'REP STOSB OK', 13, 10, '$'
